#include <ostream>
#include <string>

#include <doctest/doctest.h>

#include "client/reportes.h"

using ventrik::cliente::tapar_ipv6;

TEST_CASE("PartesIpv6PeroLaHoraNo") {
  CHECK(tapar_ipv6("a las 14:05:33 en 2001:db8::1 ok") == "a las 14:05:33 en *** ok");
  CHECK(tapar_ipv6("fe80::1") == "***");
  CHECK(tapar_ipv6("hora 14:05:33") == "hora 14:05:33");
  CHECK(tapar_ipv6("hora 9:05") == "hora 9:05");
  CHECK(tapar_ipv6("1:2:3:4:5:6:7:8") == "***");
  CHECK(tapar_ipv6("abc:def:123") == "***");
  CHECK(tapar_ipv6("pasa 1::1 y ::1 y 2001:db8:85a3::8a2e:370:7334") == "pasa *** y *** y ***");
}

TEST_CASE("PartesIpv6CorchetesYZona") {
  CHECK(tapar_ipv6("destino [2001:db8::1]:7700 fin") == "destino ***:7700 fin");
  CHECK(tapar_ipv6("local fe80::1%12 fin") == "local *** fin");
  CHECK(tapar_ipv6("mayusculas 2001:DB8::1 fin") == "mayusculas *** fin");
  CHECK(tapar_ipv6("[fe80::1%12]:7700") == "***:7700");
  CHECK(tapar_ipv6("FE80::ABCD%eth0") == "***");
  const std::string salida = tapar_ipv6("a [2001:db8::1]:7700 b 2001:DB8::2 c fe80::1%12");
  CHECK(salida.find("2001") == std::string::npos);
  CHECK(salida.find("fe80") == std::string::npos);
  CHECK(salida.find("%12") == std::string::npos);
  CHECK(salida.find("[") == std::string::npos);
  CHECK(salida.find(":7700") != std::string::npos);
}
