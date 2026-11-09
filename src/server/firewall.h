#pragma once

#include <cstdint>

#include "common/protocol/hostear.h"

namespace ventrik::servidor {

inline int abrir_en_el_firewall(std::uint16_t) { return static_cast<int>(protocolo::SalidaServidor::error); }

}
