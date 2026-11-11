#include "relay/relay.h"

#include "common/protocol/pedidos.h"

#include <algorithm>
#include <array>

namespace ventrik::relay {

std::chrono::milliseconds Relay::armar(Listos& listos, Instante ahora) {
  vaciar(listos);
  Instante plazo = ahora + kEsperaMaxima;
  poner(listos, despertador_.socket(), true, false);
  poner(listos, udp4_, true, false);
  poner(listos, udp6_, true, false);
  if (ahora >= aceptar_desde_) {
    poner(listos, escucha4_, true, false);
    poner(listos, escucha6_, true, false);
  } else {
    plazo = std::min(plazo, aceptar_desde_);
  }
  for (const auto& entrante : entrantes_) {
    if (entrante && entrante->socket.valido()) {
      poner(listos, entrante->socket, true, false);
      plazo = std::min(plazo, entrante->limite);
    }
  }
  for (const auto& consulta : consultas_) {
    if (!consulta || consulta->conexion.cortada()) {
      continue;
    }
    const ConexionDeConsulta& c = consulta->conexion;
    poner(listos, c.socket(), !c.quiere_escribir(), c.quiere_escribir() || !c.por_enviar().empty());
    if (c.datos_guardados()) {
      plazo = ahora;
    }
    if (!c.cifrada()) {
      plazo = std::min(plazo, c.limite());
    } else {
      plazo = std::min(plazo, c.ultimo_dato() + (consulta->anotado ? opciones_.inactividad_servidor : opciones_.inactividad_programa));
    }
  }
  armar_puentes(listos, plazo, ahora);
  pruebas_.poner_en(listos);
  plazo = std::min({plazo, pruebas_.proximo_plazo(), puentes_.proximo_plazo()});
  if (plazo <= ahora) {
    return std::chrono::milliseconds(0);
  }
  return std::min(kEsperaMaxima, std::chrono::ceil<std::chrono::milliseconds>(plazo - ahora));
}

void Relay::atender_udp(const red::Socket& udp, Instante ahora) {
  if (!udp.valido()) {
    return;
  }
  std::array<std::uint8_t, protocolo::kMaximoDatagrama> datagrama{};
  for (int vuelta = 0; vuelta < kDatagramasPorVuelta; ++vuelta) {
    const auto recibido = red::recibir_de(udp, datagrama);
    if (!recibido) {
      return;
    }
    const auto datos = gsl::span<const std::uint8_t>(datagrama).first(recibido->largo);
    if (pruebas_.cuantas() > 0) {
      pruebas_.eco_udp(recibido->origen, datos);
    }
    const Reenvio reenvio = voz_.recibir(recibido->origen, datos, ahora);
    if (!reenvio.destino) {
      continue;
    }
    if (reenvio.es_voz) {
      ServidorAnotado* destino = servidores_.por_id(reenvio.servidor);
      if (destino == nullptr) {
        continue;
      }
      if (destino->velocidad.disponible(ahora) == 0 || total_.disponible(ahora) == 0) {
        continue;
      }
      if (!servidores_.sumar_cuota(*destino, reenvio.datos.size(), ahora)) {
        registro_.avisar(EventoRelay::cuota_agotada, destino->ip, ahora);
        continue;
      }
      destino->velocidad.gastar(reenvio.datos.size());
      total_.gastar(reenvio.datos.size());
    }
    red::enviar_a(reenvio.destino->familia == red::Familia::ipv6 ? udp6_ : udp4_, *reenvio.destino, reenvio.datos);
  }
}

}
