#include <chrono>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <vector>

#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "relay/opciones.h"
#include "relay/prueba.h"
#include <doctest/doctest.h>

namespace {

using ventrik::relay::InicioDePrueba;
using ventrik::relay::OpcionesDePrueba;
using ventrik::relay::OpcionesRelay;
using ventrik::relay::PruebasDePuerto;
using ventrik::relay::Reloj;

ventrik::protocolo::RelayPedirPrueba pedido_de(std::uint16_t puerto) {
  ventrik::protocolo::RelayPedirPrueba pedido;
  pedido.puerto = puerto;
  pedido.tcp = true;
  pedido.udp = true;
  return pedido;
}

InicioDePrueba pedir(PruebasDePuerto& pruebas, std::uint32_t consulta, std::uint32_t ip, ventrik::relay::Instante ahora) {
  ventrik::protocolo::NumeroDePrueba numero{};
  const std::vector<ventrik::red::Subred> redes;
  return pruebas.pedir(consulta, ventrik::red::Direccion{ip, 5000}, pedido_de(40000), redes, numero, ahora);
}

}

TEST_CASE("PruebasDePuertoConOpcionesDePrueba") {
  static_assert(std::is_same_v<decltype(OpcionesDePrueba::pruebas_a_la_vez), std::size_t>);
  static_assert(std::is_same_v<decltype(OpcionesDePrueba::pruebas_por_hora_por_ip), double>);
  static_assert(std::is_same_v<decltype(OpcionesDePrueba::pruebas_por_hora_total), double>);
  static_assert(std::is_same_v<decltype(OpcionesDePrueba::probar_esta_pc), bool>);
  static_assert(!std::is_copy_constructible_v<PruebasDePuerto>);

  const OpcionesDePrueba por_defecto;
  const OpcionesRelay del_relay;
  CHECK(por_defecto.pruebas_a_la_vez == del_relay.pruebas_a_la_vez);
  CHECK(por_defecto.pruebas_por_hora_por_ip == del_relay.pruebas_por_hora_por_ip);
  CHECK(por_defecto.pruebas_por_hora_total == del_relay.pruebas_por_hora_total);
  CHECK(por_defecto.probar_esta_pc == del_relay.probar_esta_pc);

  const ventrik::relay::Instante t0 = Reloj::now();
  OpcionesDePrueba opciones;
  opciones.pruebas_a_la_vez = 2;
  opciones.pruebas_por_hora_total = 100;
  PruebasDePuerto pruebas(opciones, t0);
  opciones.pruebas_a_la_vez = 100;
  opciones.probar_esta_pc = true;
  CHECK(pedir(pruebas, 1, 0xCB007105u, t0) == InicioDePrueba::numero);
  CHECK(pedir(pruebas, 2, 0xCB007106u, t0) == InicioDePrueba::numero);
  CHECK(pedir(pruebas, 3, 0xCB007107u, t0) == InicioDePrueba::ocupado);
  CHECK(pedir(pruebas, 4, 0x7F000001u, t0) == InicioDePrueba::misma_red);
  CHECK(pruebas.cuantas() == 2);

  OpcionesDePrueba con_esta_pc;
  con_esta_pc.probar_esta_pc = true;
  PruebasDePuerto de_la_casa(con_esta_pc, t0);
  CHECK(pedir(de_la_casa, 1, 0x7F000001u, t0) == InicioDePrueba::numero);
}

TEST_CASE("PruebasDePuertoConOpcionesDePruebaDesdeElRelay") {
  const ventrik::relay::Instante t0 = Reloj::now();
  OpcionesRelay del_relay;
  del_relay.pruebas_a_la_vez = 1;
  del_relay.pruebas_por_hora_por_ip = 1;
  PruebasDePuerto pruebas(del_relay, t0);
  del_relay.pruebas_a_la_vez = 50;
  CHECK(pedir(pruebas, 1, 0xCB007105u, t0) == InicioDePrueba::numero);
  CHECK(pedir(pruebas, 2, 0xCB007106u, t0) == InicioDePrueba::ocupado);
  pruebas.olvidar(1);
  CHECK(pedir(pruebas, 3, 0xCB007105u, t0) == InicioDePrueba::demasiadas);
}
