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

TEST_CASE("Relay elegido: con usar_relay en 0 no hay relay") {
  cliente::Guardados guardados;
  cliente::poner_ajuste(guardados, cliente::Ajuste::usar_relay, 0);
  cliente::ServidorGuardado guardado;
  guardado.caminos.relay = relay(1, 4000);
  CHECK_FALSE(cliente::elegir_relay(guardados, relay(2, 5000), &guardado));
  CHECK_FALSE(cliente::elegir_relay(guardados, std::nullopt, &guardado));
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

TEST_CASE("Relay elegido: recordar no repite huellas ni pasa de 8") {
  cliente::Guardados guardados;
  cliente::recordar_relay(guardados, relay(1, 4000));
  cliente::recordar_relay(guardados, relay(2, 4001));
  REQUIRE(guardados.relays.size() == 2);
  CHECK(guardados.relays.front().huella == relay(2, 0).huella);

  auto cambiado = relay(1, 4999);
  cambiado.nombre = "nuevo nombre";
  cliente::recordar_relay(guardados, cambiado);
  REQUIRE(guardados.relays.size() == 2);
  CHECK(guardados.relays[0].huella == relay(2, 0).huella);
  CHECK(guardados.relays[1].nombre == "nuevo nombre");
  CHECK(guardados.relays[1].camino.direccion.puerto == 4999);

  for (std::uint8_t marca = 10; marca < 30; ++marca) {
    cliente::recordar_relay(guardados, relay(marca, static_cast<std::uint16_t>(5000 + marca)));
  }
  REQUIRE(guardados.relays.size() == ventrik::protocolo::kMaximoRelays);
  CHECK(guardados.relays.front().huella == relay(29, 0).huella);
  for (std::size_t i = 0; i < guardados.relays.size(); ++i) {
    for (std::size_t j = i + 1; j < guardados.relays.size(); ++j) {
      CHECK(guardados.relays[i].huella != guardados.relays[j].huella);
    }
  }
}
