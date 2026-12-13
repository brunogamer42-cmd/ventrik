#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "caminos_de_prueba.h"
#include "client/guardados.h"
#include "client/lista_de_directorios.h"
#include "client/ui/hostear.h"
#include "common/protocol/caminos.h"
#include <doctest/doctest.h>

namespace {
namespace ui = ventrik::ui;
namespace cliente = ventrik::cliente;
using ventrik::protocolo::RelayConocido;

RelayConocido conocido(const std::string& nombre, std::uint8_t marca, std::uint16_t puerto) {
  RelayConocido resultado;
  resultado.nombre = nombre;
  resultado.camino = caminos_de_prueba::camino_nombre(nombre + ".ventrik.example", puerto);
  resultado.huella.fill(marca);
  return resultado;
}

RelayConocido oficial() { return conocido("oficial", 50, 7702); }
RelayConocido agregado() { return conocido("agregado", 1, 7702); }
RelayConocido relay() { return conocido("relay", 7, 7703); }

ui::RedDelPaso paso_con(bool upnp, bool usar_relay, bool con_relays) {
  ui::RedDelPaso paso;
  paso.config.upnp = upnp;
  paso.config.usar_relay = usar_relay;
  if (con_relays) {
    paso.config.relays.push_back(relay());
  }
  return paso;
}

constexpr std::uint16_t kPuerto = 7701;
}

TEST_CASE("PedidoSinRelaysUsaElDirectorio") {
  const auto pedido = ui::pedido_de_prueba(paso_con(false, false, false), cliente::Guardados{}, oficial(), kPuerto);
  REQUIRE(pedido);
  CHECK(pedido->por_directorio);
  CHECK(pedido->relay.huella == oficial().huella);
  CHECK(pedido->puerto == kPuerto);
}

TEST_CASE("PedidoConRelaysUsaElRelay") {
  const auto pedido = ui::pedido_de_prueba(paso_con(false, true, true), cliente::Guardados{}, oficial(), kPuerto);
  REQUIRE(pedido);
  CHECK_FALSE(pedido->por_directorio);
  CHECK(pedido->relay.huella == relay().huella);
  CHECK_FALSE(pedido->upnp);
}

TEST_CASE("PedidoPorDirectorioNoAbreUpnpConRelayMarcado") {
  const auto pedido = ui::pedido_de_prueba(paso_con(true, true, false), cliente::Guardados{}, oficial(), kPuerto);
  REQUIRE(pedido);
  CHECK(pedido->por_directorio);
  CHECK_FALSE(pedido->upnp);
}

TEST_CASE("PedidoPorDirectorioNoAbreUpnpConRelayApagadoYUpnpTildado") {
  cliente::Guardados guardados;
  cliente::agregar_directorio(guardados, agregado());
  cliente::poner_ajuste(guardados, cliente::Ajuste::directorio_oficial, 0);
  const auto pedido = ui::pedido_de_prueba(paso_con(true, false, false), guardados, oficial(), kPuerto);
  REQUIRE(pedido);
  CHECK(pedido->por_directorio);
  CHECK(pedido->relay.huella == agregado().huella);
  CHECK_FALSE(pedido->upnp);
}

TEST_CASE("PedidoConRelaysSigueLaReglaDeHoy") {
  const cliente::Guardados guardados;
  const auto con_upnp = ui::pedido_de_prueba(paso_con(true, false, true), guardados, oficial(), kPuerto);
  REQUIRE(con_upnp);
  CHECK(con_upnp->upnp);
  CHECK_FALSE(con_upnp->por_directorio);

  auto sin_upnp = paso_con(true, false, true);
  sin_upnp.sin_upnp = true;
  const auto pedido_sin_upnp = ui::pedido_de_prueba(sin_upnp, guardados, oficial(), kPuerto);
  REQUIRE(pedido_sin_upnp);
  CHECK_FALSE(pedido_sin_upnp->upnp);

  auto publicas = paso_con(false, false, true);
  publicas.config.abrir_en_redes_publicas = true;
  const auto pedido_publicas = ui::pedido_de_prueba(publicas, guardados, oficial(), kPuerto);
  REQUIRE(pedido_publicas);
  CHECK(pedido_publicas->publicas);
  CHECK_FALSE(pedido_publicas->upnp);
}

TEST_CASE("PedidoSinNadaNoHayPedido") {
  cliente::Guardados guardados;
  cliente::poner_ajuste(guardados, cliente::Ajuste::directorio_oficial, 0);
  CHECK_FALSE(ui::pedido_de_prueba(paso_con(false, false, false), guardados, oficial(), kPuerto).has_value());
  CHECK_FALSE(ui::pedido_de_prueba(paso_con(false, false, false), cliente::Guardados{}, std::nullopt, kPuerto).has_value());
}

TEST_CASE("PedirIpPorDirectorioNoPrueba") {
  CHECK_FALSE(ui::pedido_de_prueba(paso_con(false, false, false), cliente::Guardados{}, oficial(), 0).has_value());
  const auto con_relay = ui::pedido_de_prueba(paso_con(false, true, true), cliente::Guardados{}, oficial(), 0);
  REQUIRE(con_relay);
  CHECK_FALSE(con_relay->por_directorio);
  CHECK(con_relay->puerto == 0);
}
