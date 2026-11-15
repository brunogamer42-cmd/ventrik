#include <cstdint>
#include <string>

#include "caminos_de_prueba.h"
#include "client/guardados.h"
#include "common/protocol/caminos.h"
#include <doctest/doctest.h>

#include "client/lista_de_relays.h"

namespace {
ventrik::protocolo::EnlaceDeRelay relay_de_lista(std::uint8_t marca) {
  ventrik::protocolo::EnlaceDeRelay relay;
  relay.camino = caminos_de_prueba::camino_nombre("relay" + std::to_string(marca) + ".ventrik.example", 7703);
  relay.huella.fill(marca);
  return relay;
}
}

TEST_CASE("Lista de relays: un enlace ventrik://relay se lee y uno roto, de invitacion o con huella en cero no") {
  namespace cliente = ventrik::cliente;
  const auto relay = relay_de_lista(3);
  const auto leido = cliente::relay_de_enlace("  " + ventrik::protocolo::armar_enlace(relay) + " ");
  REQUIRE(leido);
  CHECK(leido->huella == relay.huella);
  CHECK(leido->camino.nombre == relay.camino.nombre);
  CHECK(leido->camino.direccion.puerto == 7703);
  CHECK(leido->nombre == relay.camino.nombre);
  CHECK_FALSE(cliente::relay_de_enlace(""));
  CHECK_FALSE(cliente::relay_de_enlace("ventrik://relay/AAAA"));
  CHECK_FALSE(cliente::relay_de_enlace("https://ventrik.example"));
  CHECK_FALSE(cliente::relay_de_enlace("ventrik://ABCD-2347"));
  CHECK_FALSE(cliente::relay_de_enlace(ventrik::protocolo::armar_enlace(relay_de_lista(0))));
}

TEST_CASE("Lista de relays: un relay con huella en cero o con un camino que no se puede guardar no vale") {
  namespace cliente = ventrik::cliente;
  ventrik::protocolo::RelayConocido bueno;
  bueno.camino = caminos_de_prueba::camino_nombre("relay.ventrik.example", 7703);
  bueno.huella.fill(1);
  CHECK(cliente::es_relay_valido(bueno));
  auto cero = bueno;
  cero.huella.fill(0);
  CHECK_FALSE(cliente::es_relay_valido(cero));
  auto sin_puerto = bueno;
  sin_puerto.camino.direccion.puerto = 0;
  CHECK_FALSE(cliente::es_relay_valido(sin_puerto));
  auto mal_nombre = bueno;
  mal_nombre.camino.nombre = "no es un host";
  CHECK_FALSE(cliente::es_relay_valido(mal_nombre));
}

TEST_CASE("Lista de relays: agregar, repetido por huella, lleno y quitar") {
  namespace cliente = ventrik::cliente;
  cliente::Guardados guardados;
  const auto primero = cliente::relay_de_enlace(ventrik::protocolo::armar_enlace(relay_de_lista(1)));
  REQUIRE(primero);
  CHECK(cliente::agregar_relay(guardados, *primero) == cliente::AgregarRelay::agregado);
  REQUIRE(guardados.relays.size() == 1);
  auto otro_camino = *primero;
  otro_camino.camino.nombre = "otro.ventrik.example";
  CHECK(cliente::agregar_relay(guardados, otro_camino) == cliente::AgregarRelay::repetido);
  CHECK(guardados.relays.size() == 1);
  for (std::uint8_t marca = 2; marca <= ventrik::protocolo::kMaximoRelays; ++marca) {
    const auto relay = cliente::relay_de_enlace(ventrik::protocolo::armar_enlace(relay_de_lista(marca)));
    REQUIRE(relay);
    CHECK(cliente::agregar_relay(guardados, *relay) == cliente::AgregarRelay::agregado);
  }
  CHECK(guardados.relays.size() == ventrik::protocolo::kMaximoRelays);
  CHECK(guardados.relays.back().huella == relay_de_lista(ventrik::protocolo::kMaximoRelays).huella);
  const auto sobra = cliente::relay_de_enlace(ventrik::protocolo::armar_enlace(relay_de_lista(200)));
  REQUIRE(sobra);
  CHECK(cliente::agregar_relay(guardados, *sobra) == cliente::AgregarRelay::lleno);
  CHECK(guardados.relays.size() == ventrik::protocolo::kMaximoRelays);
  CHECK(cliente::quitar_relay(guardados, relay_de_lista(2).huella));
  CHECK(guardados.relays.size() == ventrik::protocolo::kMaximoRelays - 1);
  CHECK(guardados.relays[1].huella == relay_de_lista(3).huella);
  CHECK_FALSE(cliente::quitar_relay(guardados, relay_de_lista(2).huella));
  CHECK(cliente::agregar_relay(guardados, *sobra) == cliente::AgregarRelay::agregado);
}
