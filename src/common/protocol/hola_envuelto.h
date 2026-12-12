#pragma once

#include "common/protocol/bytes.h"
#include "common/protocol/mensajes.h"

namespace ventrik::protocolo {

struct HolaEnvuelto {
  static constexpr TipoMensaje kTipo = TipoMensaje::hola;
  Hola hola;
};

inline void escribir(Escritor& escritor, const HolaEnvuelto& mensaje) { escribir(escritor, mensaje.hola); }

}
