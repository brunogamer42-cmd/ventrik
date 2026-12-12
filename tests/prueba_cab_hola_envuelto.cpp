#include <type_traits>

#include <doctest/doctest.h>

#include "common/protocol/hola_envuelto.h"

using ventrik::protocolo::Hola;
using ventrik::protocolo::HolaEnvuelto;
using ventrik::protocolo::TipoMensaje;

static_assert(HolaEnvuelto::kTipo == TipoMensaje::hola);
static_assert(std::is_same_v<decltype(HolaEnvuelto::hola), Hola>);

TEST_CASE("CabeceraHolaEnvuelto") {
  const HolaEnvuelto vacio;
  CHECK(vacio.hola.protocolo_minimo == 0);
  CHECK(vacio.hola.protocolo_maximo == 0);
  CHECK(vacio.hola.funciones == 0);
}
