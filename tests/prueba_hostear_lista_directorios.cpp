#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <doctest/doctest.h>

#include "caminos_de_prueba.h"
#include "client/ui/hostear.h"
#include "common/protocol/caminos.h"
#include "common/protocol/directorio_config.h"
#include "common/protocol/lista_del_servidor.h"
#include "common/textos.h"

namespace ui = ventrik::ui;
namespace protocolo = ventrik::protocolo;
using ventrik::Clave;

namespace {
protocolo::EnlaceDeDirectorio enlace_de_directorio(std::uint8_t marca) {
  protocolo::EnlaceDeDirectorio enlace;
  enlace.camino = caminos_de_prueba::camino_nombre("directorio.ventrik.example", 7702);
  enlace.huella = caminos_de_prueba::huella_de(marca);
  return enlace;
}

protocolo::RelayConocido directorio_de_prueba(std::uint8_t marca) {
  protocolo::RelayConocido directorio;
  directorio.nombre = "d" + std::to_string(marca) + ".ventrik.example";
  directorio.camino = caminos_de_prueba::camino_nombre(directorio.nombre, 7702);
  directorio.huella = caminos_de_prueba::huella_de(marca);
  return directorio;
}

ui::ListaDelPaso lista_de_prueba() {
  protocolo::ConfigDeLista config;
  config.aparecer = true;
  config.categoria = protocolo::Categoria::charla;
  ui::ListaDelPaso lista;
  ui::poner_lista(lista, config);
  return lista;
}
}

TEST_CASE("EnlaceDeDirectorioValido") {
  const auto relay = ui::directorio_de_enlace(protocolo::armar_enlace(enlace_de_directorio(5)));
  REQUIRE(relay);
  CHECK(relay->nombre == "directorio.ventrik.example");
  CHECK(relay->camino.nombre == "directorio.ventrik.example");
  CHECK(relay->camino.direccion.puerto == 7702);
  CHECK(relay->huella == caminos_de_prueba::huella_de(5));
}

TEST_CASE("EnlaceDeRelayNoEsDirectorio") {
  protocolo::EnlaceDeRelay de_relay;
  de_relay.camino = caminos_de_prueba::camino_nombre("relay.ventrik.example", 7703);
  de_relay.huella = caminos_de_prueba::huella_de(9);
  CHECK_FALSE(ui::directorio_de_enlace(protocolo::armar_enlace(de_relay)));
  CHECK_FALSE(ui::directorio_de_enlace(""));
  CHECK_FALSE(ui::directorio_de_enlace("esto no es un enlace"));
}

TEST_CASE("NoSeAgreganMasDeOcho") {
  auto lista = lista_de_prueba();
  for (std::uint8_t marca = 20; marca < 27; ++marca) {
    lista.config.directorios.push_back(directorio_de_prueba(marca));
  }
  CHECK(lista.config.directorios.size() == 7);
  CHECK_FALSE(ui::problema_de_agregar(lista, directorio_de_prueba(40)));
  lista.config.directorios.push_back(directorio_de_prueba(27));
  REQUIRE(lista.config.directorios.size() == 8);
  const auto problema = ui::problema_de_agregar(lista, directorio_de_prueba(40));
  REQUIRE(problema);
  CHECK(*problema == Clave::hostear_publica_lleno);
}

TEST_CASE("DirectorioRepetidoNoSeAgrega") {
  auto lista = lista_de_prueba();
  lista.config.directorios.push_back(directorio_de_prueba(20));
  const auto repetido = ui::problema_de_agregar(lista, directorio_de_prueba(20));
  REQUIRE(repetido);
  CHECK(*repetido == Clave::hostear_publica_repetido);
  CHECK_FALSE(ui::problema_de_agregar(lista, directorio_de_prueba(21)));

  for (std::uint8_t marca = 21; marca < 28; ++marca) {
    lista.config.directorios.push_back(directorio_de_prueba(marca));
  }
  REQUIRE(lista.config.directorios.size() == 8);
  const auto ambos = ui::problema_de_agregar(lista, directorio_de_prueba(20));
  REQUIRE(ambos);
  CHECK(*ambos == Clave::hostear_publica_repetido);
}
