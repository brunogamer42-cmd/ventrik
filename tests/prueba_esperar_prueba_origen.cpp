#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include <gsl/gsl>

#include "common/protocol/bytes.h"
#include "common/protocol/pedidos.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;

namespace {
using Bytes = std::vector<std::uint8_t>;

Bytes en_bytes(const EsperarPruebaDePuerto& mensaje) {
  Escritor escritor;
  escribir(escritor, mensaje);
  REQUIRE(escritor.ok());
  return escritor.datos();
}

std::optional<EsperarPruebaDePuerto> leido(const Bytes& bytes) {
  return leer_mensaje<EsperarPruebaDePuerto>(gsl::span<const std::uint8_t>(bytes));
}

Bytes crudo(std::uint8_t familia, std::uint32_t ipv4, std::uint8_t ultimo_ipv6) {
  Bytes bytes(32, 9);
  bytes.push_back(familia);
  for (std::size_t i = 0; i < 4; ++i) {
    bytes.push_back(static_cast<std::uint8_t>((ipv4 >> (8 * i)) & 0xFF));
  }
  Bytes ipv6(16, 0);
  ipv6[15] = ultimo_ipv6;
  bytes.insert(bytes.end(), ipv6.begin(), ipv6.end());
  return bytes;
}
}

TEST_CASE("EsperarPruebaDePuertoLlevaElOrigen") {
  EsperarPruebaDePuerto sin_origen;
  sin_origen.numero.fill(9);
  const Bytes vacio = en_bytes(sin_origen);
  REQUIRE(vacio.size() == 53);
  CHECK(Bytes(vacio.begin(), vacio.begin() + 32) == Bytes(32, 9));
  CHECK(Bytes(vacio.begin() + 32, vacio.end()) == Bytes(21, 0));
  const auto leido_vacio = leido(vacio);
  REQUIRE(leido_vacio);
  CHECK(leido_vacio->numero == sin_origen.numero);
  CHECK_FALSE(leido_vacio->origen.has_value());

  EsperarPruebaDePuerto con_v4;
  con_v4.numero.fill(9);
  ventrik::red::Direccion v4;
  v4.ipv4 = 0x7F000001;
  v4.puerto = 7701;
  con_v4.origen = v4;
  const Bytes bytes_v4 = en_bytes(con_v4);
  REQUIRE(bytes_v4.size() == 53);
  CHECK(bytes_v4[32] == 4);
  CHECK(bytes_v4[33] == 0x01);
  CHECK(bytes_v4[34] == 0x00);
  CHECK(bytes_v4[35] == 0x00);
  CHECK(bytes_v4[36] == 0x7F);
  CHECK(Bytes(bytes_v4.begin() + 37, bytes_v4.end()) == Bytes(16, 0));
  const auto leido_v4 = leido(bytes_v4);
  REQUIRE(leido_v4);
  REQUIRE(leido_v4->origen);
  CHECK(leido_v4->origen->familia == ventrik::red::Familia::ipv4);
  CHECK(leido_v4->origen->ipv4 == 0x7F000001);
  CHECK(leido_v4->origen->puerto == 0);

  EsperarPruebaDePuerto con_v6;
  con_v6.numero.fill(9);
  ventrik::red::Direccion v6;
  v6.familia = ventrik::red::Familia::ipv6;
  v6.ipv6 = {0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
  v6.puerto = 7701;
  con_v6.origen = v6;
  const Bytes bytes_v6 = en_bytes(con_v6);
  REQUIRE(bytes_v6.size() == 53);
  CHECK(bytes_v6[32] == 6);
  CHECK(Bytes(bytes_v6.begin() + 33, bytes_v6.begin() + 37) == Bytes(4, 0));
  CHECK(Bytes(bytes_v6.begin() + 37, bytes_v6.end()) == Bytes(v6.ipv6.begin(), v6.ipv6.end()));
  const auto leido_v6 = leido(bytes_v6);
  REQUIRE(leido_v6);
  REQUIRE(leido_v6->origen);
  CHECK(leido_v6->origen->familia == ventrik::red::Familia::ipv6);
  CHECK(leido_v6->origen->ipv6 == v6.ipv6);
  CHECK(leido_v6->origen->puerto == 0);

  for (const Bytes& bytes : {vacio, bytes_v4, bytes_v6}) {
    for (std::size_t largo = 0; largo < bytes.size(); ++largo) {
      CHECK_FALSE(leer_mensaje<EsperarPruebaDePuerto>(gsl::span<const std::uint8_t>(bytes).first(largo)));
    }
    Bytes de_mas = bytes;
    de_mas.push_back(0);
    CHECK_FALSE(leido(de_mas));
  }
}

TEST_CASE("EsperarPruebaConOrigenRaroNoSeLee") {
  CHECK(leido(crudo(0, 0, 0)));
  CHECK(leido(crudo(4, 0x0A000001, 0)));
  CHECK(leido(crudo(6, 0, 1)));
  CHECK_FALSE(leido(crudo(1, 0, 0)));
  CHECK_FALSE(leido(crudo(5, 0, 0)));
  CHECK_FALSE(leido(crudo(255, 0, 0)));
  CHECK_FALSE(leido(crudo(0, 1, 0)));
  CHECK_FALSE(leido(crudo(0, 0, 1)));
  CHECK_FALSE(leido(crudo(4, 0x0A000001, 1)));
  CHECK_FALSE(leido(crudo(6, 1, 1)));
}
