#pragma once

#include "common/protocol/caminos.h"
#include "common/red/red.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>

namespace ventrik::relay {
void escribir_linea(std::string_view texto);
protocolo::Camino camino_del_enlace(const std::string& publica, std::uint16_t puerto);
const std::atomic<bool>& sigue_andando();
bool atender_cierre(HANDLE evento, HANDLE& espera, const red::Despertador* despertador = nullptr);
void soltar_cierre();
}
