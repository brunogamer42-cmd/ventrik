#include "directorio.h"

#include <chrono>
#include <utility>

namespace ventrik::directorio {

void Directorio::armar(relay::Listos& listos, Instante ahora) const {
  relay::vaciar(listos);
  relay::poner(listos, despertador_.socket(), true, false);
  relay::poner(listos, udp_, true, false);
  if (ahora >= aceptar_desde_) {
    relay::poner(listos, escucha_, true, false);
  }
  for (const auto& consulta : consultas_) {
    if (!consulta->conexion.cortada()) {
      relay::poner(listos, consulta->conexion.socket(), !consulta->conexion.quiere_escribir(),
                   consulta->conexion.quiere_escribir() || !consulta->conexion.por_enviar().empty());
    }
  }
  comprobaciones_.poner_en(listos);
  pruebas_.poner_en(listos);
}

void Directorio::aceptar(const relay::Listos& listos, Instante ahora) {
  if (ahora < aceptar_desde_ || !relay::para_leer(listos, escucha_)) {
    return;
  }
  constexpr int kAceptadasPorVuelta = 16;
  for (int i = 0; i < kAceptadasPorVuelta; ++i) {
    bool fallo = false;
    auto aceptada = red::aceptar(escucha_, fallo);
    if (!aceptada) {
      if (fallo) {
        aceptar_desde_ = ahora + std::chrono::seconds(1);
      }
      return;
    }
    const auto origen = aceptada->second;
    const auto veredicto = proteccion_.nueva_conexion(origen, ahora);
    if (veredicto.decision != servidor::Decision::aceptar) {
      if (veredicto.avisar) {
        registro_.avisar(veredicto.decision == servidor::Decision::bloqueada ? EventoDirectorio::bloqueada
                                                                            : EventoDirectorio::demasiado_rapido,
                         origen, ahora);
      }
      continue;
    }
    const auto lugar = topes_de_consultas_.entrar(origen, libro_.tiene_ip(origen));
    if (!lugar) {
      continue;
    }
    consultas_.push_back(std::make_unique<ConsultaDirectorio>(siguiente_id_++, std::move(aceptada->first), origen,
                                                              *config_, ahora + opciones_.tiempo_para_saludar, *lugar));
  }
}

}
