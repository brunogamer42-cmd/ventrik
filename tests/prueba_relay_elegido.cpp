#include <cstdint>
#include <optional>
#include <string>

#include "client/guardados.h"
#include "client/relay_elegido.h"
#include <doctest/doctest.h>

namespace {
namespace cliente = ventrik::cliente;
using ventrik::protocolo::Camino;
using ventrik::protocolo::RelayConocido;
using ventrik::protocolo::TipoDeCamino;

RelayConocido relay(std::uint8_t marca, std::uint16_t puerto) {
  RelayConocido nuevo;
  nuevo.nombre = "relay " + std::to_string(marca);
  nuevo.camino = Camino{TipoDeCamino::ipv4, {0x0A000001u, puerto}, ""};
  nuevo.huella.fill(marca);
  return nuevo;
}

}

TEST_CASE("Relay elegido: usar_relay en 0 no lo decide elegir_relay sino quien conecta") {
  cliente::Guardados guardados;
  cliente::poner_ajuste(guardados, cliente::Ajuste::usar_relay, 0);
  cliente::ServidorGuardado guardado;
  guardado.caminos.relay = relay(1, 4000);
  const auto del_enlace = cliente::elegir_relay(guardados, relay(2, 5000), &guardado);
  REQUIRE(del_enlace);
  CHECK(del_enlace->direccion.puerto == 5000);
  const auto del_guardado = cliente::elegir_relay(guardados, std::nullopt, &guardado);
  REQUIRE(del_guardado);
  CHECK(del_guardado->direccion.puerto == 4000);
}

TEST_CASE("Relay elegido: el del enlace gana sobre el del servidor guardado") {
  cliente::Guardados guardados;
  cliente::ServidorGuardado guardado;
  guardado.caminos.relay = relay(1, 4000);
  const auto del_enlace = cliente::elegir_relay(guardados, relay(2, 5000), &guardado);
  REQUIRE(del_enlace);
  CHECK(del_enlace->direccion.puerto == 5000);
  const auto del_guardado = cliente::elegir_relay(guardados, std::nullopt, &guardado);
  REQUIRE(del_guardado);
  CHECK(del_guardado->direccion.puerto == 4000);
}

TEST_CASE("Relay elegido: sin enlace ni servidor guardado no hay relay") {
  cliente::Guardados guardados;
  guardados.relays.push_back(relay(1, 4000));
  CHECK_FALSE(cliente::elegir_relay(guardados, std::nullopt, nullptr));
  cliente::ServidorGuardado sin_relay;
  CHECK_FALSE(cliente::elegir_relay(guardados, std::nullopt, &sin_relay));
}

TEST_CASE("Relay elegido: el relay conocido con la misma huella da su camino") {
  cliente::Guardados guardados;
  guardados.relays.push_back(relay(3, 6000));
  guardados.relays.push_back(relay(2, 7000));
  const auto elegido = cliente::elegir_relay(guardados, relay(2, 5000), nullptr);
  REQUIRE(elegido);
  CHECK(elegido->direccion.puerto == 7000);
  const auto otro = cliente::elegir_relay(guardados, relay(9, 5000), nullptr);
  REQUIRE(otro);
  CHECK(otro->direccion.puerto == 5000);
}

TEST_CASE("Relay elegido: para el codigo corto va el primero, aunque usar_relay este en 0") {
  cliente::Guardados guardados;
  CHECK_FALSE(cliente::relay_para_codigo(guardados));
  guardados.relays.push_back(relay(4, 4000));
  guardados.relays.push_back(relay(5, 5000));
  cliente::poner_ajuste(guardados, cliente::Ajuste::usar_relay, 0);
  const auto primero = cliente::relay_para_codigo(guardados);
  REQUIRE(primero);
  CHECK(primero->huella == relay(4, 0).huella);
}

TEST_CASE("Relay elegido: recordar no agrega relays ni cambia camino ni orden y solo completa un nombre vacio") {
  cliente::Guardados guardados;
  cliente::recordar_relay(guardados, relay(1, 4000));
  CHECK(guardados.relays.empty());

  auto sin_nombre = relay(1, 4000);
  sin_nombre.nombre.clear();
  guardados.relays = {sin_nombre, relay(2, 4001)};
  auto llegado = relay(1, 4999);
  llegado.nombre = "nuevo nombre";
  cliente::recordar_relay(guardados, llegado);
  auto otro = relay(2, 9999);
  otro.nombre = "otro nombre";
  cliente::recordar_relay(guardados, otro);
  cliente::recordar_relay(guardados, relay(3, 4002));
  REQUIRE(guardados.relays.size() == 2);
  CHECK(guardados.relays[0].huella == relay(1, 0).huella);
  CHECK(guardados.relays[0].nombre == "nuevo nombre");
  CHECK(guardados.relays[0].camino.direccion.puerto == 4000);
  CHECK(guardados.relays[1].huella == relay(2, 0).huella);
  CHECK(guardados.relays[1].nombre == "relay 2");
  CHECK(guardados.relays[1].camino.direccion.puerto == 4001);
}

TEST_CASE("Relay elegido: solo por relay si no hay puerto o si lo guardado es el relay") {
  const auto uno = relay(1, 4000);
  const ventrik::red::Direccion del_relay{0x0A000001u, 4000};
  const ventrik::red::Direccion otra{0x0A000002u, 7700};
  CHECK(cliente::solo_por_relay(ventrik::red::Direccion{0x0A000002u, 0}, std::nullopt, nullptr));
  CHECK(cliente::solo_por_relay(del_relay, uno.camino, nullptr));
  CHECK_FALSE(cliente::solo_por_relay(otra, uno.camino, nullptr));
  CHECK_FALSE(cliente::solo_por_relay(otra, std::nullopt, nullptr));
  cliente::ServidorGuardado guardado;
  auto por_nombre = uno;
  por_nombre.camino = Camino{TipoDeCamino::nombre, {0, 7700}, "relay.ejemplo.org"};
  guardado.caminos.relay = por_nombre;
  CHECK(cliente::solo_por_relay(otra, por_nombre.camino, &guardado));
  CHECK_FALSE(cliente::solo_por_relay(ventrik::red::Direccion{0x0A000002u, 7701}, por_nombre.camino, &guardado));
  guardado.caminos.relay = uno;
  CHECK_FALSE(cliente::solo_por_relay(otra, uno.camino, &guardado));
}
