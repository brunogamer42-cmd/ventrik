#include <cstddef>

#include "caminos_de_prueba.h"
#include "directory/opciones_directorio.h"
#include "directory/topes_directorio.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;

namespace {
OpcionesDirectorio opciones_de_consultas(std::size_t en_total, std::size_t reservadas, std::size_t por_ip,
                                         std::size_t por_bloque) {
  OpcionesDirectorio opciones;
  opciones.consultas_en_total = en_total;
  opciones.consultas_reservadas = reservadas;
  opciones.consultas_por_ip = por_ip;
  opciones.consultas_por_bloque = por_bloque;
  return opciones;
}

red::Direccion origen(const char* texto) { return caminos_de_prueba::ip(texto); }
}

TEST_CASE("FaltaDiceQueTopeFalta") {
  SUBCASE("nada") {
    const auto opciones = opciones_de_consultas(4, 2, 2, 16);
    TopesDeConsultas topes(opciones);
    CHECK(topes.falta(origen("203.0.113.1:40000"), false) == FaltaDeLugar::nada);
    CHECK(topes.falta(origen("203.0.113.1:40000"), true) == FaltaDeLugar::nada);
    REQUIRE(topes.entrar(origen("203.0.113.1:40000"), false).has_value());
    CHECK(topes.falta(origen("203.0.113.2:40000"), false) == FaltaDeLugar::nada);
  }
  SUBCASE("ip") {
    const auto opciones = opciones_de_consultas(10, 2, 2, 16);
    TopesDeConsultas topes(opciones);
    REQUIRE(topes.entrar(origen("203.0.113.1:40000"), false).has_value());
    REQUIRE(topes.entrar(origen("203.0.113.1:40001"), false).has_value());
    CHECK(topes.falta(origen("203.0.113.1:40002"), false) == FaltaDeLugar::ip);
    CHECK(topes.falta(origen("203.0.113.1:40002"), true) == FaltaDeLugar::ip);
    CHECK(topes.falta(origen("203.0.113.2:40002"), false) == FaltaDeLugar::nada);
  }
  SUBCASE("bloque") {
    const auto opciones = opciones_de_consultas(10, 2, 4, 2);
    TopesDeConsultas topes(opciones);
    REQUIRE(topes.entrar(origen("203.0.113.1:40000"), false).has_value());
    REQUIRE(topes.entrar(origen("203.0.113.2:40000"), false).has_value());
    CHECK(topes.falta(origen("203.0.113.3:40000"), false) == FaltaDeLugar::bloque);
    CHECK(topes.falta(origen("203.0.113.3:40000"), true) == FaltaDeLugar::bloque);
    CHECK(topes.falta(origen("192.168.7.3:40000"), false) == FaltaDeLugar::nada);
  }
  SUBCASE("comunes") {
    const auto opciones = opciones_de_consultas(4, 2, 4, 16);
    TopesDeConsultas topes(opciones);
    REQUIRE(topes.entrar(origen("203.0.113.1:40000"), false).has_value());
    REQUIRE(topes.entrar(origen("203.0.113.2:40000"), false).has_value());
    CHECK(topes.falta(origen("203.0.113.3:40000"), false) == FaltaDeLugar::comunes);
    CHECK(topes.falta(origen("203.0.113.3:40000"), true) == FaltaDeLugar::nada);
  }
  SUBCASE("todas") {
    const auto opciones = opciones_de_consultas(4, 2, 4, 16);
    TopesDeConsultas topes(opciones);
    REQUIRE(topes.entrar(origen("203.0.113.1:40000"), false).has_value());
    REQUIRE(topes.entrar(origen("203.0.113.2:40000"), false).has_value());
    REQUIRE(topes.entrar(origen("203.0.113.3:40000"), true).has_value());
    REQUIRE(topes.entrar(origen("203.0.113.4:40000"), true).has_value());
    CHECK(topes.falta(origen("203.0.113.5:40000"), true) == FaltaDeLugar::todas);
    CHECK(topes.falta(origen("203.0.113.5:40000"), false) == FaltaDeLugar::comunes);
    CHECK_FALSE(topes.entrar(origen("203.0.113.5:40000"), true).has_value());
  }
}

TEST_CASE("FaltaMiraPrimeroLaIpYElBloque") {
  const auto opciones = opciones_de_consultas(4, 2, 1, 16);
  TopesDeConsultas topes(opciones);
  REQUIRE(topes.entrar(origen("203.0.113.1:40000"), false).has_value());
  REQUIRE(topes.entrar(origen("203.0.113.2:40000"), false).has_value());
  CHECK(topes.falta(origen("203.0.113.1:40001"), false) == FaltaDeLugar::ip);
  CHECK(topes.falta(origen("203.0.113.9:40001"), false) == FaltaDeLugar::comunes);
}

TEST_CASE("FaltaNoCambiaLosContadores") {
  const auto opciones = opciones_de_consultas(4, 2, 2, 16);
  TopesDeConsultas topes(opciones);
  REQUIRE(topes.entrar(origen("203.0.113.1:40000"), false).has_value());
  const std::size_t antes = topes.cuantas();
  CHECK(topes.falta(origen("203.0.113.2:40000"), false) == FaltaDeLugar::nada);
  CHECK(topes.falta(origen("203.0.113.1:40000"), true) == FaltaDeLugar::nada);
  CHECK(topes.cuantas() == antes);
}
