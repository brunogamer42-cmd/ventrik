#include "directorio.h"

#include <chrono>
#include <optional>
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

bool Directorio::ceder_lugar(FaltaDeLugar falta, Instante ahora) {
  if (falta == FaltaDeLugar::nada || falta == FaltaDeLugar::ip || falta == FaltaDeLugar::bloque) {
    return false;
  }

  std::optional<std::size_t> elegida;
  bool elegida_sin_bytes = false;
  Instante limite_elegida{};

  const auto considerar = [&](bool solo_comunes) {
    for (std::size_t i = 0; i < consultas_.size(); ++i) {
      const auto& consulta = *consultas_[i];
      if (consulta.saludada || consulta.conexion.cortada()) {
        continue;
      }
      if (solo_comunes && consulta.lugar.reservada) {
        continue;
      }
      if (ahora - (consulta.conexion.limite() - opciones_.tiempo_para_saludar) < opciones_.cede_sin_saludo) {
        continue;
      }
      const bool sin_bytes = consulta.conexion.bytes_recibidos() == std::size_t{};
      bool mejor = false;
      if (!elegida) {
        mejor = true;
      } else if (sin_bytes && !elegida_sin_bytes) {
        mejor = true;
      } else if (sin_bytes == elegida_sin_bytes && consulta.conexion.limite() < limite_elegida) {
        mejor = true;
      }
      if (mejor) {
        elegida = i;
        elegida_sin_bytes = sin_bytes;
        limite_elegida = consulta.conexion.limite();
      }
    }
  };

  if (falta == FaltaDeLugar::comunes) {
    considerar(true);
  } else if (falta == FaltaDeLugar::todas) {
    considerar(true);
    if (!elegida) {
      considerar(false);
    }
  }

  if (!elegida) {
    return false;
  }
  cerrar_consulta(*elegida);
  return true;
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
    const bool tiene_ficha = libro_.tiene_ip(origen);
    auto lugar = topes_de_consultas_.entrar(origen, tiene_ficha);
    if (!lugar) {
      const auto falta = topes_de_consultas_.falta(origen, tiene_ficha);
      if (!ceder_lugar(falta, ahora)) {
        continue;
      }
      lugar = topes_de_consultas_.entrar(origen, tiene_ficha);
      if (!lugar) {
        continue;
      }
    }
    consultas_.push_back(std::make_unique<ConsultaDirectorio>(siguiente_id_++, std::move(aceptada->first), origen,
                                                              *config_, ahora + opciones_.tiempo_para_saludar, *lugar));
  }
}

}
