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
using std::chrono::seconds;

TEST_CASE("PrimeraVezMuestraAnotando") {
  Montaje montaje;
  const auto identidad = prueba::identidad_nueva();
  AnotacionesEnDirectorios anotaciones;
  anotaciones.poner({directorio_de(montaje)}, identidad, std::chrono::steady_clock::now());
  anotaciones.poner_ficha(ficha_por_relay());
  anotaciones.tomar_cambio();
  CHECK(estado_de(anotaciones, 0) == EstadoDeLista::esperando);
  anotaciones.atender(std::chrono::steady_clock::now());
  CHECK(estado_de(anotaciones, 0) == EstadoDeLista::anotando);
  CHECK(anotaciones.tomar_cambio());
  CHECK(anotaciones.tomar_avisos().empty());
  CHECK(anotaciones.activos(std::chrono::steady_clock::now()).empty());
  anotaciones.cerrar();
}

TEST_CASE("SinFichaNoEmpiezaNada") {
  Montaje montaje;
  const auto identidad = prueba::identidad_nueva();
  AnotacionesEnDirectorios anotaciones;
  anotaciones.poner({directorio_de(montaje)}, identidad, std::chrono::steady_clock::now());
  anotaciones.poner_ficha(FichaArmada{});
  anotaciones.tomar_cambio();
  girar(anotaciones, seconds(0), milliseconds(200), [] { return false; });
  CHECK(estado_de(anotaciones, 0) == EstadoDeLista::esperando);
  CHECK(anotaciones.para_leer().empty());
  CHECK(anotaciones.para_escribir().empty());
  CHECK(anotaciones.tomar_avisos().empty());
}

TEST_CASE("UnaConsultaALaVez") {
  Montaje montaje;
  const auto identidad = prueba::identidad_nueva();
  Bombeo<false> bombeo(montaje.directorio);
  AnotacionesEnDirectorios anotaciones;
  anotaciones.poner({directorio_de(montaje), directorio_en(puerto_cerrado(), caminos_de_prueba::huella_de(7))}, identidad,
                    std::chrono::steady_clock::now());
  anotaciones.poner_ficha(ficha_por_relay());
  bool a_la_vez = false;
  girar(anotaciones, seconds(0), seconds(10), [&] {
    const auto primero = estado_de(anotaciones, 0);
    if (primero == EstadoDeLista::anotando && estado_de(anotaciones, 1) != EstadoDeLista::esperando) {
      a_la_vez = true;
    }
    return primero == EstadoDeLista::pendiente;
  });
  bombeo.parar();
  CHECK_FALSE(a_la_vez);
  CHECK(estado_de(anotaciones, 0) == EstadoDeLista::pendiente);
  girar(anotaciones, seconds(0), seconds(15),
        [&] { return estado_de(anotaciones, 1) == EstadoDeLista::sin_respuesta; });
  CHECK(estado_de(anotaciones, 1) == EstadoDeLista::sin_respuesta);
}

TEST_CASE("NombreQueNoResuelveEsSinRespuesta") {
  const auto identidad = prueba::identidad_nueva();
  AnotacionesEnDirectorios anotaciones;
  protocolo::RelayConocido directorio;
  directorio.nombre = "Sin nombre";
  directorio.camino = caminos_de_prueba::camino_nombre("no-existe.invalid", 7702);
  directorio.huella = caminos_de_prueba::huella_de(3);
  anotaciones.poner({directorio}, identidad, std::chrono::steady_clock::now());
  anotaciones.poner_ficha(ficha_por_relay());
  const auto ahora = girar(anotaciones, seconds(0), seconds(20),
                           [&] { return estado_de(anotaciones, 0) == EstadoDeLista::sin_respuesta; });
  CHECK(estado_de(anotaciones, 0) == EstadoDeLista::sin_respuesta);
  const auto avisos = anotaciones.tomar_avisos();
  REQUIRE(avisos.size() == 1);
  CHECK(avisos[0].estado.estado == EstadoDeLista::sin_respuesta);
  CHECK(anotaciones.activos(ahora).empty());
  CHECK(anotaciones.para_leer().empty());
}

TEST_CASE("NombreDeDirectorioQueDaIpPrivadaNoSeUsa") {
  Montaje montaje;
  const auto identidad = prueba::identidad_nueva();
  Bombeo<false> bombeo(montaje.directorio);
  AnotacionesEnDirectorios anotaciones;
  protocolo::RelayConocido directorio;
  directorio.nombre = "Por nombre";
  directorio.camino = caminos_de_prueba::camino_nombre("localhost", montaje.directorio.puerto());
  directorio.huella = montaje.directorio.huella().bytes();
  anotaciones.poner({directorio}, identidad, std::chrono::steady_clock::now());
  anotaciones.poner_ficha(ficha_por_relay());
  const auto ahora = girar(anotaciones, seconds(0), seconds(20),
                           [&] { return estado_de(anotaciones, 0) == EstadoDeLista::sin_respuesta; });
  bombeo.parar();
  CHECK(estado_de(anotaciones, 0) == EstadoDeLista::sin_respuesta);
  CHECK(montaje.registro.veces(ventrik::directorio::EventoDirectorio::anotado) == 0);
  CHECK(montaje.directorio.libro().cuantas() == 0);
  CHECK(anotaciones.activos(ahora).empty());
}

TEST_CASE("AnotadoGuardaLaIpDelDirectorio") {
  Montaje montaje;
  const auto identidad = prueba::identidad_nueva();
  Bombeo<false> bombeo(montaje.directorio);
  AnotacionesEnDirectorios anotaciones;
  const auto ahora = anotar_hasta_pendiente(anotaciones, identidad, montaje);
  bombeo.parar();
  REQUIRE(estado_de(anotaciones, 0) == EstadoDeLista::pendiente);
  const auto activos = anotaciones.activos(ahora);
  REQUIRE(activos.size() == 1);
  CHECK(activos[0].huella == montaje.directorio.huella().bytes());
  CHECK(activos[0].ip == red::Direccion{prueba::kLocal, montaje.directorio.puerto()});
  CHECK(anotaciones.para_leer().empty());
  CHECK(anotaciones.para_escribir().empty());
}

TEST_CASE("AvisoSoloCuandoCambiaElEstado") {
  Montaje montaje;
  const auto identidad = prueba::identidad_nueva();
  Bombeo<false> bombeo(montaje.directorio);
  AnotacionesEnDirectorios anotaciones;
  anotar_hasta_pendiente(anotaciones, identidad, montaje);
  bombeo.parar();
  const auto avisos = anotaciones.tomar_avisos();
  REQUIRE(avisos.size() == 1);
  CHECK(avisos[0].estado.estado == EstadoDeLista::pendiente);
  CHECK(avisos[0].estado.huella == montaje.directorio.huella().bytes());
  CHECK(avisos[0].donde == red::Direccion{prueba::kLocal, montaje.directorio.puerto()});
  CHECK(anotaciones.tomar_avisos().empty());
  girar(anotaciones, seconds(0), milliseconds(300), [] { return false; });
  CHECK(anotaciones.tomar_avisos().empty());
  CHECK(estado_de(anotaciones, 0) == EstadoDeLista::pendiente);
}
