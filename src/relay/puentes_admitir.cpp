#include "relay/puentes.h"
#include "common/cifrado/inicio.h"
#include <algorithm>
#include <iterator>
#include <vector>

namespace ventrik::relay {

bool Puentes::cabe_ip(const red::Direccion& ip, bool unidos, std::size_t por_ip) const {
  std::vector<red::Direccion> usadas;
  for (const std::unique_ptr<Puente>& puente : puentes_) {
    const bool a_medias = puente->etapa == EtapaPuente::saludando || puente->etapa == EtapaPuente::esperando_datos;
    if (unidos ? puente->etapa == EtapaPuente::unido : a_medias) {
      usadas.push_back(puente->ip);
    }
  }
  return cabe_por_bloques(usadas, ip, por_ip);
}

Llamado Puentes::revisar_saludo(Puente& puente, const protocolo::SaludoBinario& saludo, TablaDeServidores& tabla,
                                Instante ahora) {
  if (saludo.clase != protocolo::ClaseDeSaludo::puente) {
    return Llamado::cortar;
  }
  ServidorAnotado* destino = tabla.por_huella(saludo.valor);
  if (destino == nullptr) {
    return Llamado::cortar;
  }
  if (tabla.bloqueada(destino->id, puente.ip, ahora)) {
    return Llamado::cortar;
  }
  if (destino->cuota.agotada(ahora)) {
    return Llamado::lleno;
  }
  if (contar(destino->id, EtapaPuente::esperando_datos) >= opciones_.medias_por_servidor ||
      contar(destino->id, EtapaPuente::unido) >= opciones_.otras_por_servidor ||
      !cabe_ip(puente.ip, true, opciones_.otras_por_ip)) {
    return Llamado::lleno;
  }
  if (cifrado::aleatorio(nullptr, puente.pase.data(), puente.pase.size()) != 0) {
    return Llamado::cortar;
  }
  puente.servidor = destino->id;
  puente.etapa = EtapaPuente::esperando_datos;
  puente.limite = ahora + opciones_.vence_pase;
  return Llamado::avisar_al_servidor;
}

Admision Puentes::admitir(std::uint32_t servidor, const protocolo::Pase32& pase, std::uint16_t tope) {
  Puente* puente = por_pase(servidor, pase);
  if (puente == nullptr) {
    return Admision::no_esta;
  }
  if (puente->etapa == EtapaPuente::admitido) {
    return Admision::admitida;
  }
  if (admitidas(servidor) >= tope) {
    puente->cortar = true;
    return Admision::lleno;
  }
  puente->etapa = EtapaPuente::admitido;
  return Admision::admitida;
}

void Puentes::cortar_ip(std::uint32_t servidor, const red::Direccion& ip) {
  for (auto& puente : puentes_) {
    if (puente->servidor == servidor && bloque_de(puente->ip, 64) == bloque_de(ip, 64)) {
      puente->cortar = true;
    }
  }
}

void Puentes::cortar_servidor(std::uint32_t servidor) {
  for (auto& puente : puentes_) {
    if (puente->servidor == servidor) {
      puente->cortar = true;
    }
  }
}

std::uint16_t Puentes::admitidas(std::uint32_t servidor) const {
  return static_cast<std::uint16_t>(contar(servidor, EtapaPuente::admitido));
}

void Puentes::vencer(Instante ahora) {
  for (auto& puente : puentes_) {
    if (puente->etapa != EtapaPuente::admitido && ahora >= puente->limite) {
      puente->cortar = true;
    } else if ((puente->etapa == EtapaPuente::unido || puente->etapa == EtapaPuente::admitido) &&
               ahora - puente->ultimo_dato >= opciones_.inactividad_puente) {
      puente->cortar = true;
    }
  }
}

std::vector<std::uint32_t> Puentes::quitar_cortados() {
  std::vector<std::uint32_t> ids;
  for (const auto& puente : puentes_) {
    if (puente->cortar) {
      ids.push_back(puente->id);
    }
  }
  puentes_.erase(std::remove_if(puentes_.begin(), puentes_.end(),
                                [](const std::unique_ptr<Puente>& puente) { return puente->cortar; }),
                 puentes_.end());
  return ids;
}

Instante Puentes::proximo_plazo() const {
  Instante minimo = Instante::max();
  for (const auto& puente : puentes_) {
    if (puente->etapa != EtapaPuente::admitido && puente->limite < minimo) {
      minimo = puente->limite;
    }
    if ((puente->etapa == EtapaPuente::unido || puente->etapa == EtapaPuente::admitido) &&
        puente->ultimo_dato + opciones_.inactividad_puente < minimo) {
      minimo = puente->ultimo_dato + opciones_.inactividad_puente;
    }
  }
  return minimo;
}

}

