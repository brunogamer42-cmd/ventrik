#include <vector>

#include "client/direcciones_aceptables.h"
#include <doctest/doctest.h>

namespace red = ventrik::red;

TEST_CASE("Direcciones aceptables: lo resuelto a esta PC o a una red privada ajena no queda") {
  std::vector<red::Direccion> resueltas(4);
  resueltas[0].ipv4 = 0x7F000001u;
  resueltas[0].puerto = 4000;
  resueltas[1].ipv4 = 0x0A7B2D43u;
  resueltas[1].puerto = 4000;
  resueltas[2].ipv4 = 0x08080808u;
  resueltas[2].puerto = 4000;
  resueltas[3].ipv4 = 0x08080404u;
  resueltas[3].puerto = 80;
  const auto quedan = ventrik::cliente::solo_aceptables(resueltas);
  REQUIRE(quedan.size() == 1);
  CHECK(quedan[0].ipv4 == 0x08080808u);
  CHECK(quedan[0].puerto == 4000);
  CHECK(ventrik::cliente::solo_aceptables({}).empty());
}
