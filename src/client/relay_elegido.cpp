#include "client/relay_elegido.h"

#include <algorithm>

namespace ventrik::cliente {

std::optional<protocolo::Camino> elegir_relay(const Guardados& guardados,
                                              const std::optional<protocolo::RelayConocido>& del_enlace,
                                              const ServidorGuardado* guardado) {
  if (ajuste_o(guardados, Ajuste::usar_relay, kUsarRelayDeFabrica) == 0) {
    return std::nullopt;
  }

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

  if (encontrado != guardados.relays.end()) {
    encontrado->nombre = relay.nombre;
    encontrado->camino = relay.camino;
  } else {
    guardados.relays.insert(guardados.relays.begin(), relay);
  }

  if (guardados.relays.size() > protocolo::kMaximoRelays) {
    guardados.relays.resize(protocolo::kMaximoRelays);
  }
}

}
