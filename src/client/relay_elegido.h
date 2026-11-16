#pragma once

#include <optional>

#include "client/guardados.h"
#include "common/protocol/caminos.h"

namespace ventrik::cliente {

std::optional<protocolo::Camino> elegir_relay(const Guardados& guardados,
                                              const std::optional<protocolo::RelayConocido>& del_enlace,
                                              const ServidorGuardado* guardado);
bool solo_por_relay(const red::Direccion& destino, const std::optional<protocolo::Camino>& relay,
                    const ServidorGuardado* guardado);
std::optional<protocolo::RelayConocido> relay_para_codigo(const Guardados& guardados);
void recordar_relay(Guardados& guardados, const protocolo::RelayConocido& relay);

}
