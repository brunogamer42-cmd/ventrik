#include "client/lista_del_directorio.h"

#include "common/protocol/mensajes.h"
#include "common/protocol/negociacion.h"
#include "common/protocol/relay.h"
#include "common/version.h"

#include <atomic>
#include <cstdint>
#include <optional>

#include <gsl/gsl>

namespace ventrik::cliente {

protocolo::HolaEnvuelto hola_del_programa() {
  protocolo::HolaEnvuelto envuelto{};
  envuelto.hola.protocolo_minimo = protocolo::kProtocoloMinimoDelDirectorio;
  envuelto.hola.protocolo_maximo = protocolo::kProtocoloMinimoDelDirectorio;
  envuelto.hola.programa = kVersionPrograma;
  envuelto.hola.funciones = 0;
  return envuelto;
}

PasoDeLista atender_marco(VueltaDeLista& vuelta, const protocolo::Marco& marco) {
  const auto cortada = [&vuelta]() {
    vuelta.fin.emplace();
    vuelta.fin->resultado = ResultadoDeLista::cortada;
    return PasoDeLista::terminar;
  };
  const auto cuerpo = gsl::span<const std::uint8_t>(marco.cuerpo);
  switch (marco.tipo) {
    case static_cast<std::uint16_t>(protocolo::TipoMensaje::bienvenida): {
      if (vuelta.bienvenida) {
        return cortada();
      }
      const auto bienvenida = protocolo::leer_bienvenida(cuerpo);
      if (!bienvenida || !protocolo::aceptar_bienvenida(hola_del_programa().hola, *bienvenida)) {
        return cortada();
      }
      vuelta.bienvenida = true;
      return PasoDeLista::seguir;
    }
    case static_cast<std::uint16_t>(protocolo::TipoMensaje::rechazo): {
      if (!protocolo::leer_rechazo(cuerpo)) {
        return cortada();
      }
      vuelta.fin.emplace();
      vuelta.fin->resultado = ResultadoDeLista::otra_version;
      return PasoDeLista::terminar;
    }
    case static_cast<std::uint16_t>(protocolo::TipoMensaje::relay_desafio): {
      if (!vuelta.bienvenida || vuelta.desafio.has_value()) {
        return cortada();
      }
      const auto desafio = protocolo::leer_mensaje<protocolo::RelayDesafio>(cuerpo);
      if (!desafio) {
        return cortada();
      }
      if (desafio->dificultad > protocolo::kMaximaDificultadAceptada) {
        vuelta.fin.emplace();
        vuelta.fin->resultado = ResultadoDeLista::dificil;
        return PasoDeLista::terminar;
      }
      vuelta.desafio = *desafio;
      return PasoDeLista::pedir;
    }
    case static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_sin_cambios): {
      if (!vuelta.desafio.has_value()) {
        return cortada();
      }
      const auto sin_cambios = protocolo::leer_mensaje<protocolo::DirectorioSinCambios>(cuerpo);
      if (!sin_cambios) {
        return cortada();
      }
      vuelta.fin.emplace();
      vuelta.fin->resultado = ResultadoDeLista::sin_cambios;
      vuelta.fin->version = sin_cambios->version;
      return PasoDeLista::terminar;
    }
    case static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_parte_de_lista): {
      if (!vuelta.desafio.has_value()) {
        return cortada();
      }
      if (!vuelta.armado.has_value()) {
        vuelta.armado.emplace(protocolo::ReglasDeEnlace{});
      }
      if (!vuelta.armado->agregar(cuerpo)) {
        return cortada();
      }
      if (vuelta.armado->completa()) {
        const auto version = vuelta.armado->version();
        vuelta.fin.emplace();
        vuelta.fin->resultado = ResultadoDeLista::nueva;
        vuelta.fin->version = version;
        vuelta.fin->fichas = vuelta.armado->soltar();
        return PasoDeLista::terminar;
      }
      return PasoDeLista::seguir;
    }
    case static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_negado): {
      const auto negado = protocolo::leer_mensaje<protocolo::DirectorioNegado>(cuerpo);
      if (!negado) {
        return cortada();
      }
      vuelta.fin.emplace();
      vuelta.fin->resultado = ResultadoDeLista::negado;
      vuelta.fin->motivo = negado->motivo;
      vuelta.fin->segundos_de_espera = negado->segundos_de_espera;
      return PasoDeLista::terminar;
    }
    case static_cast<std::uint16_t>(protocolo::TipoMensaje::ping):
    case static_cast<std::uint16_t>(protocolo::TipoMensaje::pong):
      return PasoDeLista::seguir;
    default:
      return cortada();
  }
}

std::optional<std::uint64_t> calcular_prueba(const protocolo::RelayDesafio& desafio,
                                             const cifrado::Huella::Bytes& huella_directorio,
                                             const std::atomic<bool>& cortar) {
  if (desafio.dificultad == 0) {
    return std::uint64_t{0};
  }
  for (std::uint64_t prueba = 0;; ++prueba) {
    if (protocolo::prueba_de_trabajo_valida(desafio.desafio, huella_directorio, prueba, desafio.dificultad)) {
      return prueba;
    }
    if ((prueba & 4095u) == 4095u && cortar.load()) {
      return std::nullopt;
    }
  }
}

}
