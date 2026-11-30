#include <winsock2.h>
#include <windows.h>

#include "libro_de_prueba.h"

using namespace ventrik;
using namespace ventrik::directorio;
using namespace libro_de_prueba;

namespace {

const char* kOrigenA = "203.0.113.20:40000";
const char* kOrigenB = "203.0.113.21:41000";
const char* kOrigenC = "203.0.113.22:42000";

OpcionesDirectorio con_una_pendiente_por_relay_e_ip() {
  OpcionesDirectorio opciones = opciones_amplias();
  opciones.pendientes_por_relay_por_ip = 1;
  return opciones;
}

}

TEST_CASE("RenovarDesdeOtraIpNoPasaElTopeDePendientesPorRelayEIp") {
  Banco banco(con_una_pendiente_por_relay_e_ip());
  Libro& libro = banco.libro;
  const RelayDeFicha relay = relay_por_ip("203.0.113.5:7703");
  REQUIRE(anotado(anotar_por_relay(libro, 1, kOrigenA, relay, en(0))) != nullptr);
  REQUIRE(anotado(anotar_por_relay(libro, 2, kOrigenB, relay, en(1))) != nullptr);

  const auto respuesta = anotar_por_relay(libro, 2, kOrigenA, relay, en(2));
  REQUIRE(negado(respuesta) != nullptr);
  CHECK(negado(respuesta)->motivo == MotivoDirectorio::demasiado_rapido);
  REQUIRE(libro.buscar(huella(2)) != nullptr);
  CHECK(libro.buscar(huella(2))->origen == caminos_de_prueba::ip(kOrigenB));
  CHECK(libro.cuantas() == 2);
}

TEST_CASE("RenovarDesdeOtraIpSinPendientesEnEseRelaySigueEntrando") {
  Banco banco(con_una_pendiente_por_relay_e_ip());
  Libro& libro = banco.libro;
  const RelayDeFicha relay = relay_por_ip("203.0.113.5:7703");
  REQUIRE(anotado(anotar_por_relay(libro, 1, kOrigenA, relay, en(0))) != nullptr);
  REQUIRE(anotado(anotar_por_relay(libro, 2, kOrigenB, relay, en(1))) != nullptr);

  const auto respuesta = anotar_por_relay(libro, 2, kOrigenC, relay, en(2));
  REQUIRE(anotado(respuesta) != nullptr);
  REQUIRE(libro.buscar(huella(2)) != nullptr);
  CHECK(libro.buscar(huella(2))->origen == caminos_de_prueba::ip(kOrigenC));
  CHECK_FALSE(libro.tiene_ip(caminos_de_prueba::ip(kOrigenB)));
}
