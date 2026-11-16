#include <cstdint>
#include <optional>
#include <string>

#include "server/upnp.h"
#include <doctest/doctest.h>


TEST_CASE("Filtro69S11 el modem hallado por SSDP no es 127 y tiene que ser la puerta de enlace") {
  using ventrik::servidor::host_del_modem;
  using ventrik::servidor::host_del_modem_hallado;
  constexpr std::uint32_t kPuerta = 0xC0A80101u;
  CHECK(host_del_modem_hallado("http://192.168.1.1:5000/rootDesc.xml", kPuerta) == std::optional<std::string>("192.168.1.1"));
  CHECK(host_del_modem_hallado("http://192.168.1.1:5000/rootDesc.xml", 0) == std::optional<std::string>("192.168.1.1"));
  CHECK(host_del_modem_hallado("http://10.0.0.138/desc.xml", 0) == std::optional<std::string>("10.0.0.138"));
  CHECK_FALSE(host_del_modem_hallado("http://192.168.1.7:5000/rootDesc.xml", kPuerta).has_value());
  CHECK_FALSE(host_del_modem_hallado("http://127.0.0.1:1234/descripcion.xml", 0).has_value());
  CHECK_FALSE(host_del_modem_hallado("http://127.0.0.1:1234/descripcion.xml", 0x7F000001u).has_value());
  CHECK_FALSE(host_del_modem_hallado("http://8.8.8.8/x", 0x08080808u).has_value());
  CHECK_FALSE(host_del_modem_hallado("http://192.168.1.1", kPuerta).has_value());
  CHECK(host_del_modem("http://127.0.0.1:1234/descripcion.xml") == std::optional<std::string>("127.0.0.1"));
}
