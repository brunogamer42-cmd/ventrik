#pragma once

#include <algorithm>
#include <optional>
#include <string_view>
#include <variant>

#include "client/guardados.h"
#include "client/invitacion.h"
#include "common/protocol/caminos.h"

namespace ventrik::cliente {

enum class AgregarRelay { agregado, repetido, lleno };

inline std::optional<protocolo::RelayConocido> relay_de_enlace(std::string_view texto) {
  const auto enlace = protocolo::leer_enlace(texto, reglas_de_esta_pc());
  if (!enlace) {
    return std::nullopt;
  }
  const auto relay = std::get_if<protocolo::EnlaceDeRelay>(&*enlace);
  if (!relay) {
    return std::nullopt;
  }
  protocolo::RelayConocido conocido;
  conocido.camino = relay->camino;
  conocido.huella = relay->huella;
  if (relay->camino.tipo == protocolo::TipoDeCamino::nombre &&
      relay->camino.nombre.size() <= protocolo::kMaximoBytesNombreRelay) {
    conocido.nombre = relay->camino.nombre;
  }
  return es_relay_valido(conocido) ? std::optional<protocolo::RelayConocido>(conocido) : std::nullopt;
}

inline AgregarRelay agregar_relay(Guardados& guardados, const protocolo::RelayConocido& relay) {
  const auto repetido = std::find_if(guardados.relays.begin(), guardados.relays.end(),
                                     [&relay](const protocolo::RelayConocido& existente) {
                                       return existente.huella == relay.huella;
                                     });
  if (repetido != guardados.relays.end()) {
    return AgregarRelay::repetido;
  }
  if (guardados.relays.size() >= protocolo::kMaximoRelays) {
    return AgregarRelay::lleno;
  }
  guardados.relays.push_back(relay);
  return AgregarRelay::agregado;
}

inline bool quitar_relay(Guardados& guardados, const cifrado::Huella::Bytes& huella) {
  const auto lugar = std::find_if(guardados.relays.begin(), guardados.relays.end(),
                                  [&huella](const protocolo::RelayConocido& relay) {
                                    return relay.huella == huella;
                                  });
  if (lugar == guardados.relays.end()) {
    return false;
  }
  guardados.relays.erase(lugar);
  return true;
}

}
