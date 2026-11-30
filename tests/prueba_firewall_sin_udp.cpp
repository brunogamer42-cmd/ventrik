#include <cstdint>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include "common/protocol/hostear.h"
#include "server/firewall.h"
#include <doctest/doctest.h>

namespace {

using namespace ventrik::servidor;

std::size_t cuantas_udp(const std::vector<ReglaDeFirewall>& reglas) {
  std::size_t cuantas = 0;
  for (const ReglaDeFirewall& regla : reglas) {
    cuantas += regla.udp ? 1 : 0;
  }
  return cuantas;
}

}

TEST_CASE("DirectorioSinReglaUdp") {
  static_assert(std::is_same_v<decltype(reglas_de_firewall(std::uint16_t{}, false, false, false)), std::vector<ReglaDeFirewall>>);
  static_assert(std::is_same_v<decltype(abrir_en_el_firewall(std::uint16_t{}, false, false, false)), int>);
  static_assert(std::is_same_v<decltype(atender_opciones_de_firewall(0, nullptr, true, false)), std::optional<int>>);

  const auto sin_udp = reglas_de_firewall(7702, true, false, false);
  REQUIRE(sin_udp.size() == 1);
  CHECK(sin_udp[0].nombre == L"Ventrik TCP 7702");
  CHECK(sin_udp[0].puerto == 7702);
  CHECK_FALSE(sin_udp[0].udp);
  CHECK(sin_udp[0].publicas);
  CHECK_FALSE(sin_udp[0].solo_red_local);

  const auto con_udp = reglas_de_firewall(7702, true, false, true);
  REQUIRE(con_udp.size() == 2);
  CHECK(cuantas_udp(con_udp) == 1);
  CHECK(con_udp[0].nombre == sin_udp[0].nombre);

  const auto por_defecto = reglas_de_firewall(7702, true, false);
  REQUIRE(por_defecto.size() == 2);
  CHECK(cuantas_udp(por_defecto) == 1);
  CHECK(por_defecto[1].puerto == 7702);

  const auto con_red_local = reglas_de_firewall(7702, true, true, false);
  REQUIRE(con_red_local.size() == 2);
  CHECK(cuantas_udp(con_red_local) == 1);
  for (const ReglaDeFirewall& regla : con_red_local) {
    if (regla.udp) {
      CHECK(regla.solo_red_local);
      CHECK(regla.puerto != 7702);
    }
  }

  CHECK(reglas_de_firewall(80, true, false, false).empty());
  CHECK(reglas_de_firewall(1023, true, false, false).empty());
  CHECK(abrir_en_el_firewall(80, true, false, false) == static_cast<int>(ventrik::protocolo::SalidaServidor::uso));
  CHECK_FALSE(atender_opciones_de_firewall(1, nullptr, true, false).has_value());
}
