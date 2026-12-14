#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "caminos_de_prueba.h"
#include "client/guardados.h"
#include "client/lista_de_directorios.h"
#include "common/protocol/caminos.h"
#include <doctest/doctest.h>

namespace {
namespace cliente = ventrik::cliente;
using ventrik::protocolo::RelayConocido;

RelayConocido directorio(std::uint8_t marca) {
  RelayConocido conocido;
  conocido.nombre = "dir" + std::to_string(marca);
  conocido.camino = caminos_de_prueba::camino_nombre("dir" + std::to_string(marca) + ".ventrik.example", 7702);
  conocido.huella.fill(marca);
  return conocido;
}

RelayConocido relay(std::uint8_t marca) {
  RelayConocido conocido;
  conocido.nombre = "relay" + std::to_string(marca);
  conocido.camino = caminos_de_prueba::camino_nombre("relay" + std::to_string(marca) + ".ventrik.example", 7703);
  conocido.huella.fill(marca);
  return conocido;
}
}

TEST_CASE("AgregarDirectorioAgrega") {
  cliente::Guardados guardados;
  CHECK(cliente::agregar_directorio(guardados, directorio(1)) == cliente::AgregarDirectorio::agregado);
  CHECK(cliente::agregar_directorio(guardados, directorio(2)) == cliente::AgregarDirectorio::agregado);
  REQUIRE(guardados.directorios.size() == 2);
  CHECK(guardados.directorios[0].huella == directorio(1).huella);
  CHECK(guardados.directorios[1].huella == directorio(2).huella);
}

TEST_CASE("DirectorioRepetidoNoSeAgrega") {
  cliente::Guardados guardados;
  REQUIRE(cliente::agregar_directorio(guardados, directorio(1)) == cliente::AgregarDirectorio::agregado);
  auto otro_camino = directorio(1);
  otro_camino.camino = caminos_de_prueba::camino_nombre("otro.ventrik.example", 7702);
  CHECK(cliente::agregar_directorio(guardados, otro_camino) == cliente::AgregarDirectorio::repetido);
  CHECK(guardados.directorios.size() == 1);
}

TEST_CASE("NoSeAgreganMasDeOchoEnGuardados") {
  cliente::Guardados guardados;
  for (std::uint8_t marca = 1; marca <= 8; ++marca) {
    CHECK(cliente::agregar_directorio(guardados, directorio(marca)) == cliente::AgregarDirectorio::agregado);
  }
  CHECK(cliente::agregar_directorio(guardados, directorio(9)) == cliente::AgregarDirectorio::lleno);
  CHECK(guardados.directorios.size() == ventrik::protocolo::kMaximoDirectoriosAgregados);
  CHECK(cliente::agregar_directorio(guardados, directorio(3)) == cliente::AgregarDirectorio::repetido);
}

TEST_CASE("QuitarDirectorioLoSaca") {
  cliente::Guardados guardados;
  cliente::agregar_directorio(guardados, directorio(1));
  cliente::agregar_directorio(guardados, directorio(2));
  cliente::agregar_directorio(guardados, directorio(3));
  CHECK(cliente::quitar_directorio(guardados, directorio(2).huella));
  REQUIRE(guardados.directorios.size() == 2);
  CHECK(guardados.directorios[0].huella == directorio(1).huella);
  CHECK(guardados.directorios[1].huella == directorio(3).huella);
}

TEST_CASE("QuitarUnoInexistenteDevuelveFalso") {
  cliente::Guardados guardados;
  cliente::agregar_directorio(guardados, directorio(1));
  CHECK_FALSE(cliente::quitar_directorio(guardados, directorio(7).huella));
  CHECK(guardados.directorios.size() == 1);
}

TEST_CASE("DestinoConRelaysUsaElRelay") {
  cliente::Guardados guardados;
  cliente::agregar_directorio(guardados, directorio(1));
  const std::vector<RelayConocido> relays = {relay(7), relay(8)};
  const auto destino = cliente::destino_de_prueba(relays, guardados);
  REQUIRE(destino.destino);
  CHECK(destino.destino->huella == relay(7).huella);
  CHECK_FALSE(destino.por_directorio);
}

TEST_CASE("DestinoSinRelaysUsaElPrimerAgregado") {
  cliente::Guardados guardados;
  cliente::agregar_directorio(guardados, directorio(1));
  cliente::agregar_directorio(guardados, directorio(2));
  guardados.ajustes[100] = {1};
  const auto destino = cliente::destino_de_prueba({}, guardados);
  REQUIRE(destino.destino);
  CHECK(destino.destino->huella == directorio(1).huella);
  CHECK(destino.por_directorio);
}

TEST_CASE("SinNadaNoHayDestino") {
  const auto destino = cliente::destino_de_prueba({}, cliente::Guardados{});
  CHECK_FALSE(destino.destino.has_value());
  CHECK_FALSE(destino.por_directorio);
}

TEST_CASE("AgregarDirectorioDejaGuardadosGuardables") {
  cliente::Guardados guardados;
  guardados.nombre = "Tano";
  REQUIRE(cliente::agregar_directorio(guardados, directorio(1)) == cliente::AgregarDirectorio::agregado);
  REQUIRE(cliente::agregar_directorio(guardados, directorio(2)) == cliente::AgregarDirectorio::agregado);
  cliente::Guardados leidos;
  const auto datos = cliente::armar_guardados(guardados);
  REQUIRE(cliente::leer_guardados(datos, leidos) == cliente::LecturaGuardados::leidos);
  REQUIRE(leidos.directorios.size() == 2);
  CHECK(leidos.directorios[0].huella == directorio(1).huella);
  CHECK(leidos.directorios[0].camino.nombre == directorio(1).camino.nombre);
  CHECK(leidos.directorios[1].huella == directorio(2).huella);
}
