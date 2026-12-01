#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "caminos_de_prueba.h"
#include "common/protocol/lista_del_servidor.h"
#include "directorio_fichas_de_prueba.h"
#include "server/anotaciones.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::servidor;
using protocolo::EstadoDeLista;

namespace {
Instante inicio() { return Instante{} + std::chrono::hours(10); }

protocolo::RelayConocido directorio_numero(std::uint8_t n) {
  protocolo::RelayConocido directorio;
  directorio.nombre = "Directorio " + std::to_string(n);
  directorio.camino = caminos_de_prueba::camino_ip("203.0.113.1:7702");
  directorio.huella = caminos_de_prueba::huella_de(n);
  return directorio;
}

std::vector<protocolo::RelayConocido> lista_de(std::uint8_t cuantos) {
  std::vector<protocolo::RelayConocido> lista;
  for (std::uint8_t n = 1; n <= cuantos; ++n) {
    lista.push_back(directorio_numero(n));
  }
  return lista;
}

FichaArmada con_ficha() {
  FichaArmada armada;
  armada.ficha = directorio_de_prueba::anotada_directa();
  return armada;
}
}

TEST_CASE("PonerEsIdempotente") {
  const auto identidad = prueba::identidad_nueva();
  AnotacionesEnDirectorios anotaciones;
  const auto ahora = inicio();
  anotaciones.poner(lista_de(2), identidad, ahora);
  CHECK(anotaciones.tomar_cambio());
  CHECK_FALSE(anotaciones.tomar_cambio());
  const auto antes = anotaciones.estados();
  REQUIRE(antes.size() == 2);
  CHECK(antes[0].huella == caminos_de_prueba::huella_de(1));
  CHECK(antes[1].huella == caminos_de_prueba::huella_de(2));
  CHECK(antes[0].estado == EstadoDeLista::esperando);
  anotaciones.poner(lista_de(2), identidad, ahora + std::chrono::seconds(5));
  CHECK_FALSE(anotaciones.tomar_cambio());
  const auto despues = anotaciones.estados();
  REQUIRE(despues.size() == 2);
  CHECK(despues[0].huella == antes[0].huella);
  CHECK(despues[1].huella == antes[1].huella);
}

TEST_CASE("QuitarSinFichaSeBorra") {
  const auto identidad = prueba::identidad_nueva();
  AnotacionesEnDirectorios anotaciones;
  anotaciones.poner(lista_de(3), identidad, inicio());
  REQUIRE(anotaciones.estados().size() == 3);
  anotaciones.tomar_cambio();
  anotaciones.poner({directorio_numero(2)}, identidad, inicio());
  CHECK(anotaciones.tomar_cambio());
  const auto estados = anotaciones.estados();
  REQUIRE(estados.size() == 1);
  CHECK(estados[0].huella == caminos_de_prueba::huella_de(2));
  anotaciones.poner({}, identidad, inicio());
  CHECK(anotaciones.estados().empty());
}

TEST_CASE("ActivosVaciosSinFicha") {
  const auto identidad = prueba::identidad_nueva();
  AnotacionesEnDirectorios anotaciones;
  anotaciones.poner(lista_de(2), identidad, inicio());
  CHECK(anotaciones.activos(inicio()).empty());
  FichaArmada sin_ficha;
  sin_ficha.si_no_hay = EstadoDeLista::esperando_relay;
  anotaciones.poner_ficha(sin_ficha);
  CHECK(anotaciones.activos(inicio()).empty());
  anotaciones.poner_ficha(con_ficha());
  CHECK(anotaciones.activos(inicio()).empty());
  CHECK(anotaciones.activos(inicio() + std::chrono::minutes(5)).empty());
}

TEST_CASE("PonerFichaSinFichaMuestraElMotivo") {
  const auto identidad = prueba::identidad_nueva();
  AnotacionesEnDirectorios anotaciones;
  anotaciones.poner(lista_de(2), identidad, inicio());
  anotaciones.tomar_cambio();
  FichaArmada sin_ficha;
  sin_ficha.si_no_hay = EstadoDeLista::nombre_de_fabrica;
  anotaciones.poner_ficha(sin_ficha);
  CHECK(anotaciones.tomar_cambio());
  auto estados = anotaciones.estados();
  REQUIRE(estados.size() == 2);
  CHECK(estados[0].estado == EstadoDeLista::nombre_de_fabrica);
  CHECK(estados[1].estado == EstadoDeLista::nombre_de_fabrica);
  anotaciones.poner_ficha(sin_ficha);
  CHECK_FALSE(anotaciones.tomar_cambio());
}

TEST_CASE("PonerRespetaElOrdenYElTope") {
  const auto identidad = prueba::identidad_nueva();
  AnotacionesEnDirectorios anotaciones;
  auto lista = lista_de(12);
  lista.insert(lista.begin() + 1, directorio_numero(1));
  anotaciones.poner(lista, identidad, inicio());
  const auto estados = anotaciones.estados();
  REQUIRE(estados.size() == protocolo::kMaximoEstadosDeLista);
  for (std::size_t i = 0; i < estados.size(); ++i) {
    CHECK(estados[i].huella == caminos_de_prueba::huella_de(static_cast<std::uint8_t>(i + 1)));
  }
}

TEST_CASE("CerrarSinConsultaNoRompe") {
  const auto identidad = prueba::identidad_nueva();
  AnotacionesEnDirectorios anotaciones;
  anotaciones.poner(lista_de(2), identidad, inicio());
  anotaciones.cerrar();
  CHECK(anotaciones.para_leer().empty());
  CHECK(anotaciones.para_escribir().empty());
  CHECK(anotaciones.tomar_avisos().empty());
  CHECK(anotaciones.estados().size() == 2);
  anotaciones.cerrar();
}
