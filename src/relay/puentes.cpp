#include "relay/puentes.h"

#include "common/cifrado/huella.h"
#include "common/cifrado/secreto.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace ventrik::relay {

namespace {

bool iguales(const std::array<std::uint8_t, 32>& a, const std::array<std::uint8_t, 32>& b) {
  return cifrado::Huella(a) == cifrado::Huella(b);
}

}

Puente::~Puente() {
  cifrado::borrar(pase);
}

std::size_t Puentes::contar(std::uint32_t servidor, EtapaPuente etapa) const {
  std::size_t total = 0;
  for (const std::unique_ptr<Puente>& puente : puentes_) {
    if (puente->servidor == servidor && puente->etapa == etapa) {
      ++total;
    }
  }
  return total;
}

Puente* Puentes::nuevo(red::Socket socket, const red::Direccion& ip, Instante ahora) {
  if (puentes_.size() >= opciones_.puentes_en_total) {
    return nullptr;
  }
  if (!cabe_ip(ip, false, opciones_.medias_por_ip)) {
    return nullptr;
  }
  std::unique_ptr<Puente> puente = std::make_unique<Puente>();
  puente->id = proximo_id_++;
  if (puente->id == 0) {
    puente->id = 1;
  }
  puente->ip = ip;
  puente->programa.socket = std::move(socket);
  puente->limite = ahora + opciones_.plazo_puente;
  puente->ultimo_dato = ahora;
  Puente* puntero = puente.get();
  puentes_.push_back(std::move(puente));
  return puntero;
}

bool Puentes::unir(red::Socket& socket, const red::Direccion& origen, const protocolo::SaludoBinario& saludo,
                   TablaDeServidores& tabla, Instante ahora) {
  if (saludo.clase != protocolo::ClaseDeSaludo::datos) {
    return false;
  }
  const auto encontrado =
      std::find_if(puentes_.begin(), puentes_.end(), [&](const std::unique_ptr<Puente>& puente) {
        return !puente->cortar && puente->etapa == EtapaPuente::esperando_datos &&
               iguales(puente->pase, saludo.valor);
      });
  if (encontrado == puentes_.end()) {
    return false;
  }
  if (ahora >= (*encontrado)->limite) {
    return false;
  }
  ServidorAnotado* destino = tabla.por_id((*encontrado)->servidor);
  if (destino == nullptr || !red::misma_ip(origen, destino->ip)) {
    return false;
  }
  (*encontrado)->punta_servidor.socket = std::move(socket);
  (*encontrado)->etapa = EtapaPuente::unido;
  (*encontrado)->limite = ahora + opciones_.tiempo_para_saludar;
  (*encontrado)->ultimo_dato = ahora;
  return true;
}

Puente* Puentes::por_pase(std::uint32_t servidor, const protocolo::Pase32& pase) {
  const auto encontrado =
      std::find_if(puentes_.begin(), puentes_.end(), [&](const std::unique_ptr<Puente>& puente) {
        return puente->servidor == servidor &&
               (puente->etapa == EtapaPuente::unido || puente->etapa == EtapaPuente::admitido) &&
               iguales(pase, puente->pase);
      });
  return encontrado == puentes_.end() ? nullptr : encontrado->get();
}

}
