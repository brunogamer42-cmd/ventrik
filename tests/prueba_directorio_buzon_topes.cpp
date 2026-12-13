#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "directory/buzon.h"
#include <doctest/doctest.h>

namespace {
using namespace ventrik;
using namespace ventrik::directorio;

red::Direccion ip4(std::uint32_t a, std::uint32_t b, std::uint32_t c, std::uint32_t d, std::uint16_t puerto = 40000) {
  red::Direccion direccion;
  direccion.familia = red::Familia::ipv4;
  direccion.ipv4 = (a << 24) | (b << 16) | (c << 8) | d;
  direccion.puerto = puerto;
  return direccion;
}

red::Direccion ip6(std::uint8_t red_48, std::uint8_t subred, std::uint8_t host, std::uint16_t puerto = 40000) {
  red::Direccion direccion;
  direccion.familia = red::Familia::ipv6;
  direccion.ipv6 = {0x20, 0x01, 0x0D, 0xB8, 0x00, red_48, 0x00, subred, 0, 0, 0, 0, 0, 0, 0, host};
  direccion.puerto = puerto;
  return direccion;
}

const Instante kInicio = Reloj::now();
}

TEST_CASE("SeisReportesDesdeUnaIpNoPasan") {
  const OpcionesDirectorio opciones;
  Buzon buzon(opciones);
  const red::Direccion origen = ip4(203, 0, 113, 7);
  for (int i = 0; i < 5; ++i) {
    CHECK_FALSE(buzon.reportar(origen, kInicio + std::chrono::seconds(i)).has_value());
  }
  const auto espera = buzon.reportar(origen, kInicio + std::chrono::seconds(5));
  REQUIRE(espera.has_value());
  CHECK(*espera >= 3594);
  CHECK(*espera <= 3600);
  CHECK_FALSE(buzon.reportar(ip4(203, 0, 113, 8), kInicio + std::chrono::seconds(5)).has_value());
}

TEST_CASE("SesentaYUnReportesEnTotalNoPasan") {
  const OpcionesDirectorio opciones;
  Buzon buzon(opciones);
  for (std::uint32_t ip = 1; ip <= 12; ++ip) {
    for (int i = 0; i < 5; ++i) {
      CHECK_FALSE(buzon.reportar(ip4(203, 0, 113, ip), kInicio + std::chrono::seconds(i)).has_value());
    }
  }
  const auto espera = buzon.reportar(ip4(203, 0, 113, 99), kInicio + std::chrono::seconds(10));
  REQUIRE(espera.has_value());
  CHECK(*espera >= 1);
  CHECK(*espera <= 3600);
}

TEST_CASE("TreintaYUnaConsultasNoPasan") {
  const OpcionesDirectorio opciones;
  Buzon buzon(opciones);
  const red::Direccion origen = ip4(203, 0, 113, 7);
  for (int i = 0; i < 30; ++i) {
    CHECK_FALSE(buzon.consultar(origen, kInicio + std::chrono::seconds(i)).has_value());
  }
  const auto espera = buzon.consultar(origen, kInicio + std::chrono::seconds(30));
  REQUIRE(espera.has_value());
  CHECK(*espera >= 1);
  CHECK(*espera <= 3600);
  CHECK_FALSE(buzon.consultar(ip4(203, 0, 113, 8), kInicio + std::chrono::seconds(30)).has_value());
  CHECK_FALSE(buzon.reportar(origen, kInicio + std::chrono::seconds(30)).has_value());
}

TEST_CASE("Ipv6PorBloqueDe64") {
  const OpcionesDirectorio opciones;
  Buzon buzon(opciones);
  CHECK_FALSE(buzon.reportar(ip6(1, 5, 1), kInicio).has_value());
  CHECK_FALSE(buzon.reportar(ip6(1, 5, 2), kInicio).has_value());
  CHECK_FALSE(buzon.reportar(ip6(1, 5, 3), kInicio).has_value());
  CHECK_FALSE(buzon.reportar(ip6(1, 5, 4), kInicio).has_value());
  CHECK_FALSE(buzon.reportar(ip6(1, 5, 5), kInicio).has_value());
  CHECK(buzon.reportar(ip6(1, 5, 6), kInicio).has_value());
  CHECK_FALSE(buzon.reportar(ip6(1, 6, 1), kInicio).has_value());
}

TEST_CASE("Ipv6PorBloqueDe48") {
  const OpcionesDirectorio opciones;
  Buzon buzon(opciones);
  for (std::uint8_t subred = 1; subred <= 10; ++subred) {
    CHECK_FALSE(buzon.reportar(ip6(1, subred, 1), kInicio).has_value());
  }
  const auto espera = buzon.reportar(ip6(1, 11, 1), kInicio);
  REQUIRE(espera.has_value());
  CHECK(*espera >= 1);
  CHECK(*espera <= 3600);
  CHECK_FALSE(buzon.reportar(ip6(2, 1, 1), kInicio).has_value());

  Buzon consultas(opciones);
  for (std::uint8_t subred = 1; subred <= 12; ++subred) {
    CHECK_FALSE(consultas.consultar(ip6(1, subred, 1), kInicio).has_value());
  }
}

TEST_CASE("TopesSeOlvidanALaHora") {
  const OpcionesDirectorio opciones;
  Buzon buzon(opciones);
  const red::Direccion origen = ip4(203, 0, 113, 7);
  for (int i = 0; i < 5; ++i) {
    CHECK_FALSE(buzon.reportar(origen, kInicio).has_value());
  }
  const auto espera = buzon.reportar(origen, kInicio + std::chrono::minutes(59));
  REQUIRE(espera.has_value());
  CHECK(*espera >= 1);
  CHECK(*espera <= 60);
  CHECK_FALSE(buzon.reportar(origen, kInicio + std::chrono::minutes(60)).has_value());
}

TEST_CASE("MasDe4096IpsNoCrece") {
  OpcionesDirectorio opciones;
  opciones.reportes_en_total = 1000000;
  Buzon buzon(opciones);
  for (std::uint32_t i = 0; i < kMaximoIpsDeTopes; ++i) {
    CHECK_FALSE(buzon.reportar(ip4(192, 168, i / 256, i % 256), kInicio).has_value());
  }
  const auto espera = buzon.reportar(ip4(192, 168, 100, 1), kInicio + std::chrono::seconds(1));
  REQUIRE(espera.has_value());
  CHECK(*espera >= 1);
  CHECK(*espera <= 3600);
  CHECK_FALSE(buzon.reportar(ip4(192, 168, 100, 1), kInicio + std::chrono::minutes(61)).has_value());
}

TEST_CASE("IpSeOlvidaSinVolver") {
  const OpcionesDirectorio opciones;
  Buzon buzon(opciones);
  const red::Direccion primera = ip4(203, 0, 113, 7);
  CHECK_FALSE(buzon.reportar(primera, kInicio).has_value());
  CHECK_FALSE(buzon.reportar(ip4(203, 0, 113, 8), kInicio + std::chrono::minutes(61)).has_value());
  for (int i = 0; i < 5; ++i) {
    CHECK_FALSE(buzon.reportar(primera, kInicio + std::chrono::minutes(61)).has_value());
  }
  CHECK(buzon.reportar(primera, kInicio + std::chrono::minutes(61)).has_value());
}

TEST_CASE("SoltarRecibidosVuelveACero") {
  const OpcionesDirectorio opciones;
  Buzon buzon(opciones);
  CHECK(buzon.soltar_recibidos() == 0);
  buzon.contar_recibido();
  buzon.contar_recibido();
  CHECK(buzon.soltar_recibidos() == 2);
  CHECK(buzon.soltar_recibidos() == 0);
}
