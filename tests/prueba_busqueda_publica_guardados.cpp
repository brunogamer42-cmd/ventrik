#include <cstdint>
#include <string>
#include <vector>

#include "client/busqueda_publica.h"
#include "client/guardados.h"
#include "client/red_local.h"
#include "directorio_fichas_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::cliente;
using directorio_de_prueba::camino_ip;
using directorio_de_prueba::huella_de;
using directorio_de_prueba::ip;
using directorio_de_prueba::publica_directa;

namespace {

protocolo::FichaPublica ficha_por_relay_ip() {
  auto ficha = publica_directa();
  ficha.directo.reset();
  ficha.huella = huella_de(2);
  protocolo::RelayDeFicha relay;
  relay.camino = camino_ip("198.51.100.20:7703");
  relay.huella = huella_de(100);
  ficha.relay = relay;
  ficha.ms_al_relay = 30;
  return ficha;
}

ServidorGuardado guardado_con(std::uint8_t semilla) {
  ServidorGuardado guardado;
  guardado.direccion = ip("198.51.100.7:7700");
  guardado.huella = huella_de(semilla);
  guardado.nombre = "Mi apodo";
  guardado.nombre_servidor = "Servidor guardado";
  return guardado;
}

Encontrado encontrado_con(std::optional<std::uint8_t> semilla) {
  Encontrado encontrado;
  encontrado.direccion = ip("192.168.1.20:7700");
  if (semilla) {
    encontrado.huella = huella_de(*semilla);
  }
  encontrado.nombre = "En la casa";
  return encontrado;
}

}

TEST_CASE("MismaHuellaEsLaGuardada") {
  const auto ficha = publica_directa();
  const std::vector<ServidorGuardado> guardados = {guardado_con(50), guardado_con(1)};
  const auto cual = guardado_igual(ficha, guardados);
  REQUIRE(cual.has_value());
  CHECK(*cual == 1);
  auto con_atras = guardado_con(60);
  con_atras.atras.push_back(huella_de(1));
  const auto por_atras = guardado_igual(ficha, {guardado_con(50), con_atras});
  REQUIRE(por_atras.has_value());
  CHECK(*por_atras == 1);
  CHECK_FALSE(guardado_igual(ficha, {guardado_con(50)}).has_value());
  CHECK_FALSE(guardado_igual(ficha, {}).has_value());
}

TEST_CASE("GuardadoDeFichaLlevaElApodoDelUsuario") {
  const auto ficha = publica_directa();
  const auto guardado = guardado_de_ficha(ficha, "Pepe", 123456);
  CHECK(guardado.nombre == "Pepe");
  CHECK(guardado.nombre_servidor == ficha.ficha.nombre);
  CHECK(guardado.nombre != guardado.nombre_servidor);
  CHECK(guardado.huella == ficha.huella);
  CHECK(guardado.ultima_vez_ms == 123456);
  CHECK(guardado.respondio_ms == 123456);
}

TEST_CASE("FichaPorRelayDestinoConPuertoCero") {
  const auto por_relay = destino_de(ficha_por_relay_ip());
  CHECK(por_relay.ipv4 == 0);
  CHECK(por_relay.puerto == 0);
  const auto directa = publica_directa();
  CHECK(destino_de(directa) == *directa.directo);
}

TEST_CASE("FichaPorRelaySeGuardaSoloPorRelay") {
  const auto ficha = ficha_por_relay_ip();
  const auto guardado = guardado_de_ficha(ficha, "Pepe", 10);
  CHECK(guardado.caminos.directos.empty());
  REQUIRE(guardado.caminos.relay.has_value());
  CHECK(guardado.caminos.relay->huella == ficha.relay->huella);
  CHECK(guardado.caminos.relay->camino.direccion == ficha.relay->camino.direccion);
  CHECK(guardado.caminos.relay->nombre.empty());
  CHECK(guardado.direccion == red::normalizada(ficha.relay->camino.direccion));
  CHECK(guardado.huella == ficha.huella);
  Guardados guardados;
  CHECK(recordar(guardados, guardado, true));
  REQUIRE(guardados.servidores.size() == 1);
  CHECK(guardados.servidores[0].nombre_servidor == ficha.ficha.nombre);
  CHECK(guardados.servidores[0].caminos.directos.empty());
}

TEST_CASE("FichaDirectaSeGuardaConSuCamino") {
  const auto ficha = publica_directa();
  const auto guardado = guardado_de_ficha(ficha, "Pepe", 10);
  CHECK(guardado.direccion == red::normalizada(*ficha.directo));
  REQUIRE(guardado.caminos.directos.size() == 1);
  CHECK(guardado.caminos.directos[0].tipo == protocolo::TipoDeCamino::ipv4);
  CHECK(guardado.caminos.directos[0].direccion == *ficha.directo);
  CHECK(guardado.caminos.directos[0].nombre.empty());
  CHECK_FALSE(guardado.caminos.relay.has_value());
  auto con_relay = publica_directa();
  protocolo::RelayDeFicha relay;
  relay.camino = camino_ip("198.51.100.20:7703");
  relay.huella = huella_de(100);
  con_relay.relay = relay;
  const auto doble = guardado_de_ficha(con_relay, "Pepe", 10);
  CHECK(doble.direccion == red::normalizada(*con_relay.directo));
  CHECK(doble.caminos.directos.size() == 1);
  REQUIRE(doble.caminos.relay.has_value());
  CHECK(doble.caminos.relay->huella == relay.huella);
}

TEST_CASE("EstrellaDeServidorPorRelaySeApaga") {
  const auto ficha = ficha_por_relay_ip();
  Guardados guardados;
  CHECK_FALSE(guardado_igual(ficha, guardados.servidores).has_value());
  REQUIRE(recordar(guardados, guardado_de_ficha(ficha, "Pepe", 10), ficha.relay && !ficha.directo));
  const auto cual = guardado_igual(ficha, guardados.servidores);
  REQUIRE(cual.has_value());
  CHECK(guardados.servidores[*cual].nombre == "Pepe");
  CHECK(guardados.servidores[*cual].caminos.relay.has_value());
}

TEST_CASE("MismaHuellaEnRedLocalSinGuardarVaPorRedLocal") {
  const auto ficha = publica_directa();
  const std::vector<Encontrado> encontrados = {encontrado_con(std::nullopt), encontrado_con(50), encontrado_con(1)};
  const auto cual = en_red_local(ficha, encontrados);
  REQUIRE(cual.has_value());
  CHECK(*cual == 2);
  auto nuevo = encontrado_con(1);
  nuevo.huella_nueva = true;
  nuevo.parece_falso = true;
  const auto igual = en_red_local(ficha, {nuevo});
  REQUIRE(igual.has_value());
  CHECK(*igual == 0);
}

TEST_CASE("OtraHuellaEnRedLocalNoCuenta") {
  const auto ficha = publica_directa();
  CHECK_FALSE(en_red_local(ficha, {encontrado_con(50), encontrado_con(std::nullopt)}).has_value());
  CHECK_FALSE(en_red_local(ficha, {}).has_value());
  auto misma_direccion = encontrado_con(50);
  misma_direccion.direccion = *ficha.directo;
  CHECK_FALSE(en_red_local(ficha, {misma_direccion}).has_value());
}
