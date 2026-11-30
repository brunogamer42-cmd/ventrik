#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "directory/topes_directorio.h"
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

TEST_CASE("ListaEnteraConTopePorIp") {
  OpcionesDirectorio opciones;
  TopesDeLista topes(opciones, kInicio);
  const red::Direccion origen = ip4(203, 0, 113, 7);
  CHECK_FALSE(topes.pedir(origen, 100, kInicio).has_value());
  CHECK_FALSE(topes.pedir(origen, 100, kInicio + std::chrono::seconds(1)).has_value());
  const auto espera = topes.pedir(origen, 100, kInicio + std::chrono::seconds(2));
  REQUIRE(espera.has_value());
  CHECK(*espera >= 597);
  CHECK(*espera <= 600);
  CHECK_FALSE(topes.pedir(ip4(203, 0, 113, 8), 100, kInicio + std::chrono::seconds(2)).has_value());
  CHECK_FALSE(topes.pedir(origen, 100, kInicio + std::chrono::seconds(601)).has_value());

  TopesDeLista v6(opciones, kInicio);
  CHECK_FALSE(v6.pedir(ip6(1, 5, 1), 100, kInicio).has_value());
  CHECK_FALSE(v6.pedir(ip6(1, 5, 2), 100, kInicio).has_value());
  CHECK(v6.pedir(ip6(1, 5, 3), 100, kInicio).has_value());
  CHECK_FALSE(v6.pedir(ip6(1, 6, 1), 100, kInicio).has_value());
}

TEST_CASE("ListaConTopeTotalDeSubida") {
  OpcionesDirectorio opciones;
  opciones.bytes_de_lista_por_minuto = 6000;
  TopesDeLista topes(opciones, kInicio);
  CHECK_FALSE(topes.pedir(ip4(203, 0, 113, 1), 6000, kInicio).has_value());
  const auto espera = topes.pedir(ip4(203, 0, 113, 2), 1, kInicio);
  REQUIRE(espera.has_value());
  CHECK(*espera >= 1);
  CHECK(*espera <= 2);
  CHECK_FALSE(topes.pedir(ip4(203, 0, 113, 2), 1, kInicio + std::chrono::seconds(3)).has_value());

  TopesDeLista grande(opciones, kInicio);
  CHECK_FALSE(grande.pedir(ip4(203, 0, 113, 1), 10000, kInicio).has_value());
  const auto larga = grande.pedir(ip4(203, 0, 113, 2), 1, kInicio);
  REQUIRE(larga.has_value());
  CHECK(*larga >= 40);
  CHECK(*larga <= 42);
  CHECK_FALSE(grande.pedir(ip4(203, 0, 113, 2), 1, kInicio + std::chrono::seconds(60)).has_value());
}

TEST_CASE("ConsultasConTopePorBloque") {
  OpcionesDirectorio opciones;
  TopesDeConsultas topes(opciones);
  std::vector<LugarDeConsulta> dentro;
  for (int i = 0; i < 4; ++i) {
    const auto lugar = topes.entrar(ip4(203, 0, 113, 7), false);
    REQUIRE(lugar.has_value());
    dentro.push_back(*lugar);
  }
  CHECK_FALSE(topes.entrar(ip4(203, 0, 113, 7), false).has_value());
  topes.salir(dentro.back());
  dentro.pop_back();
  const auto otra_vez = topes.entrar(ip4(203, 0, 113, 7), false);
  REQUIRE(otra_vez.has_value());
  dentro.push_back(*otra_vez);

  for (std::uint32_t host = 8; host < 11; ++host) {
    for (int i = 0; i < 4; ++i) {
      const auto lugar = topes.entrar(ip4(203, 0, 113, host), false);
      REQUIRE(lugar.has_value());
      dentro.push_back(*lugar);
    }
  }
  CHECK(dentro.size() == 16);
  CHECK(topes.cuantas() == 16);
  CHECK_FALSE(topes.entrar(ip4(203, 0, 113, 99), false).has_value());
  CHECK(topes.entrar(ip4(203, 0, 114, 99), false).has_value());

  TopesDeConsultas v6(opciones);
  for (std::uint8_t subred = 0; subred < 16; ++subred) {
    CHECK(v6.entrar(ip6(1, subred, 1), false).has_value());
  }
  CHECK_FALSE(v6.entrar(ip6(1, 16, 1), false).has_value());
  CHECK(v6.entrar(ip6(2, 0, 1), false).has_value());
}

TEST_CASE("ReservaParaIpsConFicha") {
  OpcionesDirectorio opciones;
  opciones.consultas_en_total = 4;
  opciones.consultas_reservadas = 2;
  opciones.consultas_por_ip = 10;
  opciones.consultas_por_bloque = 100;
  TopesDeConsultas topes(opciones);

  const auto comun_1 = topes.entrar(ip4(203, 0, 113, 1), false);
  const auto comun_2 = topes.entrar(ip4(203, 0, 113, 2), false);
  REQUIRE(comun_1.has_value());
  REQUIRE(comun_2.has_value());
  CHECK_FALSE(comun_1->reservada);
  CHECK_FALSE(comun_2->reservada);
  CHECK_FALSE(topes.entrar(ip4(203, 0, 113, 3), false).has_value());

  const auto reservada_1 = topes.entrar(ip4(203, 0, 113, 4), true);
  const auto reservada_2 = topes.entrar(ip4(203, 0, 113, 5), true);
  REQUIRE(reservada_1.has_value());
  REQUIRE(reservada_2.has_value());
  CHECK(reservada_1->reservada);
  CHECK(reservada_2->reservada);
  CHECK(topes.cuantas() == 4);
  CHECK_FALSE(topes.entrar(ip4(203, 0, 113, 6), true).has_value());
  CHECK_FALSE(topes.entrar(ip4(203, 0, 113, 6), false).has_value());

  topes.salir(*reservada_1);
  CHECK(topes.cuantas() == 3);
  CHECK_FALSE(topes.entrar(ip4(203, 0, 113, 6), false).has_value());
  const auto vuelve = topes.entrar(ip4(203, 0, 113, 6), true);
  REQUIRE(vuelve.has_value());
  CHECK(vuelve->reservada);

  topes.salir(*comun_1);
  const auto con_ficha_y_lugar = topes.entrar(ip4(203, 0, 113, 7), true);
  REQUIRE(con_ficha_y_lugar.has_value());
  CHECK_FALSE(con_ficha_y_lugar->reservada);
  CHECK(topes.cuantas() == 4);
}

TEST_CASE("ListasALaVezConTope") {
  OpcionesDirectorio opciones;
  opciones.listas_a_la_vez = 2;
  TopesDeConsultas topes(opciones);
  CHECK(topes.empezar_lista());
  CHECK(topes.empezar_lista());
  CHECK_FALSE(topes.empezar_lista());
  topes.terminar_lista();
  CHECK(topes.empezar_lista());
  CHECK_FALSE(topes.empezar_lista());
  topes.terminar_lista();
  topes.terminar_lista();
  CHECK(topes.empezar_lista());
}
