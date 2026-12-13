#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <winsock2.h>
#include <windows.h>

#include "caminos_de_prueba.h"
#include "cliente_manual.h"
#include "common/cifrado/codigo_dueno.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "puerto_de_prueba.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

using namespace prueba;
using namespace ventrik::protocolo;

namespace {

ventrik::servidor::Opciones opciones_de_prueba() {
  ventrik::servidor::Opciones opciones;
  opciones.proteccion.fallas_para_bloquear = 1000;
  opciones.codigo_dueno = ventrik::cifrado::CodigoDueno::generar();
  return opciones;
}

using Manual = ClienteManual;

ventrik::red::Direccion desde_local() {
  auto desde = caminos_de_prueba::ip("127.0.0.1:1");
  desde.puerto = 0;
  return desde;
}

}

TEST_CASE("EsperarPruebaConDireccionAceptaEsaIp") {
  const auto opciones = opciones_de_prueba();
  ServidorDePrueba servidor(opciones);
  Manual duena(servidor);
  REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
  const auto numero = numero_de_prueba(41);
  EsperarPruebaDePuerto pedido;
  pedido.numero = numero;
  pedido.origen = caminos_de_prueba::ip("127.0.0.1:1");
  duena.mandar(pedido);
  CHECK_FALSE(duena.esperar<Negado>(300ms));
  const auto saludo = bytes_de_saludo(saludo_con(numero));
  CHECK(pedir_tcp(servidor.direccion(), desde_local(), saludo) == saludo);
  const auto control = armar_control_udp(control_con(numero));
  CHECK(pedir_udp(servidor.direccion(), desde_local(), control, 3s) == control);
}

TEST_CASE("EsperarPruebaSinOrigenNiRelaysNoAtiende") {
  const auto opciones = opciones_de_prueba();
  ServidorDePrueba servidor(opciones);
  Manual duena(servidor);
  REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
  const auto numero = numero_de_prueba(42);
  EsperarPruebaDePuerto pedido;
  pedido.numero = numero;
  duena.mandar(pedido);
  CHECK_FALSE(duena.esperar<Negado>(300ms));
  const auto saludo = bytes_de_saludo(saludo_con(numero));
  CHECK(pedir_tcp(servidor.direccion(), desde_local(), saludo).empty());
}

TEST_CASE("EsperarPruebaConOtraIpNoAtiendeDesdeLaLocal") {
  const auto opciones = opciones_de_prueba();
  ServidorDePrueba servidor(opciones);
  Manual duena(servidor);
  REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
  const auto numero = numero_de_prueba(43);
  EsperarPruebaDePuerto pedido;
  pedido.numero = numero;
  pedido.origen = caminos_de_prueba::ip("203.0.113.9:1");
  duena.mandar(pedido);
  CHECK_FALSE(duena.esperar<Negado>(300ms));
  const auto saludo = bytes_de_saludo(saludo_con(numero));
  CHECK(pedir_tcp(servidor.direccion(), desde_local(), saludo).empty());
}
