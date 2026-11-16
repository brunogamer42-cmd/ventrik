#include "relay/relay.h"
#include <windows.h>
#include "relay/filtros.h"
#include <string>
#include <utility>

namespace ventrik::relay {

Relay::Relay(cifrado::IdentidadServidor& identidad, OpcionesRelay opciones, RegistroDelRelay& registro)
    : identidad_(identidad),
      opciones_(std::move(opciones)),
      registro_(registro),
      config_(cifrado::ConfigTls::para_servidor(identidad)),
      proteccion_(opciones_.proteccion),
      servidores_(opciones_, Reloj::now()),
      puentes_(opciones_),
      codigos_(64, 64 * opciones_.servidores),
      pruebas_(opciones_, Reloj::now()),
      total_(opciones_.bytes_por_segundo_total, Reloj::now()),
      redes_(redes_propias()) {}

Relay::~Relay() = default;

Relay::Entrante::~Entrante() = default;

bool Relay::escuchar() {
  if (!config_ || !despertador_.ok()) {
    return false;
  }
  const red::Direccion donde = opciones_.escuchar;
  for (int vuelta = 0; vuelta < 8 && !udp4_.valido(); ++vuelta) {
    escucha4_ = red::escuchar(donde);
    const auto local = red::direccion_local(escucha4_);
    if (!escucha4_.valido() || !local) {
      break;
    }
    red::Direccion para_udp = donde;
    para_udp.puerto = local->puerto;
    udp4_ = red::abrir_udp(para_udp);
    puerto_ = local->puerto;
    if (donde.puerto != 0) {
      break;
    }
  }
  if (!udp4_.valido()) {
    escucha4_ = red::Socket();
    puerto_ = 0;
    return false;
  }
  if (donde.familia == red::Familia::ipv4 && donde.ipv4 == 0) {
    red::Direccion todas;
    todas.familia = red::Familia::ipv6;
    todas.puerto = puerto_;
    escucha6_ = red::escuchar(todas);
    if (escucha6_.valido()) {
      udp6_ = red::abrir_udp(todas);
      if (!udp6_.valido()) {
        escucha6_ = red::Socket();
      }
    }
  }
  registro_.avisar(EventoRelay::arranco, std::to_string(puerto_));
  return true;
}

Contexto Relay::contexto() {
  return Contexto{opciones_, identidad_.huella(), servidores_, puentes_, voz_, codigos_, pruebas_, proteccion_,
                  registro_, redes_, consultas_, busquedas_};
}

void Relay::correr(const std::atomic<bool>& seguir) {
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
  const auto listos = std::make_unique<Listos>();
  while (seguir) {
    const auto espera = armar(*listos, Reloj::now());
    ventrik::relay::esperar(*listos, espera);
    if (!seguir) {
      break;
    }
    const Instante ahora = Reloj::now();
    if (para_leer(*listos, despertador_.socket())) {
      despertador_.vaciar();
    }
    if (para_leer(*listos, udp4_)) {
      atender_udp(udp4_, ahora);
    }
    if (para_leer(*listos, udp6_)) {
      atender_udp(udp6_, ahora);
    }
    avanzar_consultas(*listos, ahora);
    avanzar_puentes(*listos, ahora);
    avanzar_pruebas(ahora);
    for (std::size_t i = 0; i < entrantes_.size(); ++i) {
      const auto& entrante = entrantes_[i];
      if (entrante && entrante->socket.valido() && para_leer(*listos, entrante->socket)) {
        clasificar(*entrante, ahora);
      }
    }
    if (para_leer(*listos, escucha4_)) {
      aceptar_nuevas(escucha4_, ahora);
    }
    if (para_leer(*listos, escucha6_)) {
      aceptar_nuevas(escucha6_, ahora);
    }
    vencer(ahora);
    quitar_terminadas(ahora);
  }
  registro_.avisar(EventoRelay::cerrando);
}

}
