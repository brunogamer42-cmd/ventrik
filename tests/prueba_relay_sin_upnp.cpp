#include <fstream>
#include <iterator>
#include <string>

#include "antivirus_falso.h"
#include <doctest/doctest.h>

namespace {

namespace falso = ventrik::antivirus::falso;

std::string leer_exe(const std::wstring& nombre) {
  const std::wstring ruta = falso::carpeta_del_exe() + L"\\" + nombre;
  std::ifstream entrada(ruta.c_str(), std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(entrada), std::istreambuf_iterator<char>());
}

}

TEST_CASE("RelayNoEnlazaUpnp") {
  const std::string relay = leer_exe(L"ventrik_relay.exe");
  REQUIRE(relay.size() > 100000);
  CHECK(relay.find("schemas-upnp-org") == std::string::npos);
  CHECK(relay.find("miniupnpc") == std::string::npos);
}

TEST_CASE("RelayNoEnlazaUpnpElServidorSiLoTrae") {
  const std::string servidor = leer_exe(L"ventrik_servidor.exe");
  REQUIRE(servidor.size() > 100000);
  CHECK(servidor.find("schemas-upnp-org") != std::string::npos);
}
