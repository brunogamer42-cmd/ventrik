#include <winsock2.h>
#include <windows.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "common/red/red.h"
#include "relay/registro_relay.h"
#include <doctest/doctest.h>

namespace {

struct Lineas {
  std::mutex candado;
  std::vector<std::string> todas;
  ventrik::servidor::Registro::Escribir escribir() {
    return [this](const std::string& linea) {
      const std::lock_guard<std::mutex> cerrado(candado);
      todas.push_back(linea);
    };
  }
};

ventrik::red::Direccion ipv4(std::uint32_t ip, std::uint16_t puerto) {
  return ventrik::red::Direccion{ip, puerto};
}

ventrik::red::Direccion ipv6(std::array<std::uint8_t, 16> bytes) {
  ventrik::red::Direccion direccion{0, 40000};
  direccion.familia = ventrik::red::Familia::ipv6;
  direccion.ipv6 = bytes;
  return direccion;
}

ventrik::red::Direccion ipv6_en(std::uint8_t byte6, std::uint8_t byte7, std::uint8_t byte15) {
  return ipv6({0x20, 0x01, 0x0D, 0xB8, 0, 0, byte6, byte7, 0, 0, 0, 0, 0, 0, 0, byte15});
}

}

TEST_CASE("El registro del relay: la tabla de silencios no pasa de su tope") {
  using namespace std::chrono_literals;
  Lineas lineas;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  {
    ventrik::relay::RegistroDelRelay registro(ventrik::elegir_idioma("en"), lineas.escribir());
    for (std::uint32_t i = 0; i < ventrik::relay::kMaximoSilencios; ++i) {
      registro.avisar(ventrik::relay::EventoRelay::no_es_tls, ventrik::red::Direccion{0x0A000000 + i, 40000}, t0);
      if (i % 128 == 127) {
        Sleep(5);
      }
    }
    Sleep(200);
    const std::size_t antes = [&lineas] {
      const std::lock_guard<std::mutex> cerrado(lineas.candado);
      return lineas.todas.size();
    }();
    registro.avisar(ventrik::relay::EventoRelay::no_es_tls, ventrik::red::Direccion{0x0B000001, 40000}, t0 + 1s);
    registro.avisar(ventrik::relay::EventoRelay::no_es_tls, ventrik::red::Direccion{0x0B000003, 40000}, t0 + 2s);
    registro.avisar(ventrik::relay::EventoRelay::no_es_tls, ventrik::red::Direccion{0x0B000002, 40000}, t0 + 30s);
    Sleep(200);
    const std::lock_guard<std::mutex> cerrado(lineas.candado);
    REQUIRE(lineas.todas.size() == antes + 2);
    const std::string perdidos(ventrik::texto(ventrik::elegir_idioma("en"), ventrik::Clave::relay_avisos_perdidos));
    CHECK(lineas.todas[antes].rfind(perdidos, 0) == 0);
    CHECK(lineas.todas[antes].find("11.0.0.1:40000") != std::string::npos);
    CHECK(lineas.todas.back().find("11.0.0.2:40000") != std::string::npos);
  }
}

TEST_CASE("Arreglos 69 del relay: el silencio del registro va por /48 y avisa una vez cuando se llena") {
  using namespace std::chrono_literals;
  Lineas lineas;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  {
    ventrik::relay::RegistroDelRelay registro(ventrik::elegir_idioma("en"), lineas.escribir());
    for (std::uint8_t i = 0; i < 10; ++i) {
      registro.avisar(ventrik::relay::EventoRelay::no_es_tls, ipv6_en(i, i, 1), t0);
    }
    registro.avisar(ventrik::relay::EventoRelay::no_es_tls, ipv6({0x20, 0x01, 0x0D, 0xB8, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}), t0);
    registro.avisar(ventrik::relay::EventoRelay::no_es_tls, ipv6_en(0x33, 0x44, 7), t0 + 31s);
    registro.avisar(ventrik::relay::EventoRelay::no_es_tls, ipv4(0xC0000201u, 1), t0);
    registro.avisar(ventrik::relay::EventoRelay::no_es_tls, ipv4(0xC0000202u, 1), t0);
  }
  const std::lock_guard<std::mutex> cerrado(lineas.candado);
  CHECK(lineas.todas.size() == 5);
}
