#include <chrono>
#include <cstdint>
#include <vector>

#include "anotaciones_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::servidor;
using namespace anotaciones_de_prueba;
using protocolo::EstadoDeLista;
using vuelta_de_prueba::Bombeo;
using vuelta_de_prueba::Montaje;
using std::chrono::milliseconds;
using std::chrono::minutes;
using std::chrono::seconds;

TEST_CASE("QuitarConFichaMandadaDaDeBaja") {
  Montaje montaje;
  const auto identidad = prueba::identidad_nueva();
  Bombeo<false> bombeo(montaje.directorio);
  AnotacionesEnDirectorios anotaciones;
  const auto ahora = anotar_hasta_pendiente(anotaciones, identidad, montaje);
  REQUIRE(estado_de(anotaciones, 0) == EstadoDeLista::pendiente);
  anotaciones.tomar_avisos();
  anotaciones.poner({}, identidad, ahora);
  CHECK(anotaciones.estados().empty());
  bool avisada = false;
  girar(anotaciones, seconds(301), seconds(10), [&] {
    if (!anotaciones.tomar_avisos().empty()) {
      avisada = true;
    }
    return avisada;
  });
  bombeo.parar();
  CHECK(avisada);
  CHECK(montaje.directorio.libro().cuantas() == 0);
  girar(anotaciones, seconds(301), milliseconds(300), [] { return false; });
  CHECK(anotaciones.para_leer().empty());
  anotaciones.poner({directorio_de(montaje)}, identidad, ahora);
  CHECK(estado_de(anotaciones, 0) == EstadoDeLista::esperando);
}

TEST_CASE("ActivosSoloDeLosNoQuitados") {
  Montaje montaje;
  const auto identidad = prueba::identidad_nueva();
  Bombeo<false> bombeo(montaje.directorio);
  AnotacionesEnDirectorios anotaciones;
  const auto ahora = anotar_hasta_pendiente(anotaciones, identidad, montaje);
  bombeo.parar();
  REQUIRE(estado_de(anotaciones, 0) == EstadoDeLista::pendiente);
  CHECK(anotaciones.activos(ahora).size() == 1);
  anotaciones.poner({}, identidad, ahora);
  CHECK(anotaciones.activos(ahora).empty());
}

TEST_CASE("EstadosSinLosQuitados") {
  Montaje montaje;
  const auto identidad = prueba::identidad_nueva();
  Bombeo<false> bombeo(montaje.directorio);
  AnotacionesEnDirectorios anotaciones;
  const auto ahora = anotar_hasta_pendiente(anotaciones, identidad, montaje);
  bombeo.parar();
  REQUIRE(anotaciones.estados().size() == 1);
  anotaciones.tomar_cambio();
  anotaciones.poner({}, identidad, ahora);
  CHECK(anotaciones.tomar_cambio());
  CHECK(anotaciones.estados().empty());
}

TEST_CASE("SinAnotacionPendienteNoSeFirma") {
  Montaje montaje;
  const auto identidad = prueba::identidad_nueva();
  Bombeo<false> bombeo(montaje.directorio);
  AnotacionesEnDirectorios anotaciones;
  const auto ahora = anotar_hasta_pendiente(anotaciones, identidad, montaje);
  bombeo.parar();
  REQUIRE(estado_de(anotaciones, 0) == EstadoDeLista::pendiente);
  CHECK(anotaciones.activos(ahora + minutes(9)).size() == 1);
  CHECK(anotaciones.activos(ahora + minutes(10)).size() == 1);
  CHECK(anotaciones.activos(ahora + minutes(11)).empty());
  anotaciones.poner_ficha(FichaArmada{});
  CHECK(anotaciones.activos(ahora).empty());
}
