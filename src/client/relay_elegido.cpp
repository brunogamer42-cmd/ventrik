#include "client/relay_elegido.h"

#include <algorithm>
#include "common/red/red.h"

namespace ventrik::cliente {

std::optional<protocolo::Camino> elegir_relay(const Guardados& guardados,
                                              const std::optional<protocolo::RelayConocido>& del_enlace,
                                              const ServidorGuardado* guardado) {
  std::optional<protocolo::RelayConocido> elegido;
  if (del_enlace) {
    elegido = *del_enlace;
  } else if (guardado != nullptr && guardado->caminos.relay) {
    elegido = *guardado->caminos.relay;
  } else {
    return std::nullopt;
  }

  const auto encontrado = std::find_if(guardados.relays.begin(), guardados.relays.end(),
                                       [&](const protocolo::RelayConocido& guardado_relay) {
                                         return guardado_relay.huella == elegido->huella;
                                       });

  if (encontrado != guardados.relays.end()) {
    return encontrado->camino;
  }

  return elegido->camino;
}

std::optional<protocolo::RelayConocido> relay_para_codigo(const Guardados& guardados) {
  if (!guardados.relays.empty()) {
    return guardados.relays.front();
  }

  return std::nullopt;
}

void recordar_relay(Guardados& guardados, const protocolo::RelayConocido& relay) {
  const auto encontrado = std::find_if(guardados.relays.begin(), guardados.relays.end(),
                                       [&](const protocolo::RelayConocido& guardado_relay) {
                                         return guardado_relay.huella == relay.huella;
                                       });

  if (encontrado != guardados.relays.end() && encontrado->nombre.empty()) {
    encontrado->nombre = relay.nombre;
  }
}

bool solo_por_relay(const red::Direccion& destino, const std::optional<protocolo::Camino>& relay,
                    const ServidorGuardado* guardado) {
  if (destino.puerto == 0) {
    return true;
  }

  if (relay && red::normalizada(relay->direccion) == red::normalizada(destino)) {
    return true;
  }

  if (guardado != nullptr && guardado->caminos.relay) {
    if (guardado->caminos.relay->camino.tipo == protocolo::TipoDeCamino::nombre &&
        guardado->caminos.relay->camino.direccion.puerto == destino.puerto) {
      return true;
    }
  }

  return false;
}

}
