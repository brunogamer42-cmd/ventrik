#include <winsock2.h>
#include <windows.h>

#include "libro_de_prueba.h"

using namespace ventrik;
using namespace ventrik::directorio;
using namespace libro_de_prueba;

namespace {

using Estado = TrasComprobar::Estado;

const char* kOrigenA = "203.0.113.20:40000";

RelayDeFicha relay_por_nombre(std::uint16_t puerto) {
  RelayDeFicha relay;
  relay.camino = caminos_de_prueba::camino_nombre("relay.ventrik.example", puerto);
  relay.huella = huella(100);
  return relay;
}

void listar_por_relay(Libro& libro, const RelayDeFicha& relay) {
  REQUIRE(anotado(anotar_por_relay(libro, 1, kOrigenA, relay, en(0))) != nullptr);
  REQUIRE(libro.por_comprobar(en(0), 10).size() == 1);
  REQUIRE(libro.comprobada(huella(1), true, en(1)).estado == Estado::listada);
  REQUIRE(libro.listadas() == 1);
}

}

TEST_CASE("RelayQueCambiaDePuertoSeVuelveAComprobar") {
  Banco banco;
  Libro& libro = banco.libro;
  listar_por_relay(libro, relay_por_ip("203.0.113.5:7703"));

  const auto respuesta = anotar_por_relay(libro, 1, kOrigenA, relay_por_ip("203.0.113.5:40000"), en(30));
  REQUIRE(anotado(respuesta) != nullptr);
  CHECK(anotado(respuesta)->estado == EstadoDeAnotacion::pendiente);
  CHECK(libro.listadas() == 0);
  REQUIRE(libro.buscar(huella(1)) != nullptr);
  CHECK_FALSE(libro.buscar(huella(1))->ya_paso);
  CHECK(libro.por_comprobar(en(30), 10).size() == 1);
}

TEST_CASE("RelayPorNombreQueCambiaDePuertoSeVuelveAComprobar") {
  Banco banco;
  Libro& libro = banco.libro;
  listar_por_relay(libro, relay_por_nombre(7703));

  const auto respuesta = anotar_por_relay(libro, 1, kOrigenA, relay_por_nombre(40000), en(30));
  REQUIRE(anotado(respuesta) != nullptr);
  CHECK(libro.listadas() == 0);
  CHECK(libro.por_comprobar(en(30), 10).size() == 1);
}

TEST_CASE("RelayConElMismoPuertoSigueListado") {
  Banco banco;
  Libro& libro = banco.libro;
  listar_por_relay(libro, relay_por_ip("203.0.113.5:7703"));

  const auto respuesta = anotar_por_relay(libro, 1, kOrigenA, relay_por_ip("203.0.113.5:7703"), en(30));
  REQUIRE(anotado(respuesta) != nullptr);
  CHECK(anotado(respuesta)->estado == EstadoDeAnotacion::listado);
  CHECK(libro.listadas() == 1);
  CHECK(libro.por_comprobar(en(30), 10).empty());
}
