#include <chrono>
#include <cstdint>
#include <optional>

#include "caminos_de_prueba.h"
#include "directory/comprobaciones.h"
#include "relay/listos.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;
using caminos_de_prueba::huella_de;
using std::chrono::seconds;

namespace {
struct Escucha {
  red::Socket socket = red::escuchar(red::Direccion{0x7F000001, 0});
  red::Direccion destino;

  Escucha() {
    REQUIRE(socket.valido());
    const auto local = red::direccion_local(socket);
    REQUIRE(local.has_value());
    destino = *local;
  }
};

PorComprobar pedido_de(std::uint8_t semilla, const red::Direccion& destino, bool por_relay, bool ya_paso) {
  PorComprobar pedido;
  pedido.huella = huella_de(semilla);
  pedido.camino.tipo = protocolo::TipoDeCamino::ipv4;
  pedido.camino.direccion = destino;
  pedido.por_relay = por_relay;
  pedido.ya_paso = ya_paso;
  return pedido;
}
}

TEST_CASE("UnaAbiertaPorClasePorRelay") {
  Escucha escucha;
  OpcionesDirectorio opciones;
  opciones.entre_conexiones_por_destino = seconds(0);
  Comprobaciones comprobaciones(huella_de(1), opciones);
  const Instante ahora = Reloj::now();
  const auto primera = pedido_de(10, escucha.destino, true, false);
  const auto segunda = pedido_de(11, escucha.destino, true, false);
  const auto de_las_que_pasaron = pedido_de(12, escucha.destino, true, true);
  CHECK_FALSE(comprobaciones.espera_para(escucha.destino, primera, ahora).has_value());
  REQUIRE(comprobaciones.empezar(escucha.destino, primera, ahora));
  CHECK(comprobaciones.cuantas() == 1);
  const auto espera = comprobaciones.espera_para(escucha.destino, segunda, ahora);
  REQUIRE(espera.has_value());
  CHECK(*espera == ahora + opciones.plazo_de_comprobacion);
  CHECK_FALSE(comprobaciones.espera_para(escucha.destino, de_las_que_pasaron, ahora).has_value());
  REQUIRE(comprobaciones.empezar(escucha.destino, de_las_que_pasaron, ahora));
  CHECK(comprobaciones.cuantas() == 2);
  CHECK(comprobaciones.espera_para(escucha.destino, segunda, ahora).has_value());
}

TEST_CASE("UnaConexionPorSegundoPorDestino") {
  Escucha escucha;
  OpcionesDirectorio opciones;
  Comprobaciones comprobaciones(huella_de(1), opciones);
  const Instante ahora = Reloj::now();
  const auto primera = pedido_de(10, escucha.destino, false, false);
  const auto segunda = pedido_de(11, escucha.destino, false, false);
  REQUIRE(comprobaciones.empezar(escucha.destino, primera, ahora));
  const auto espera = comprobaciones.espera_para(escucha.destino, segunda, ahora);
  REQUIRE(espera.has_value());
  CHECK(*espera == ahora + seconds(1));
  CHECK(comprobaciones.espera_para(escucha.destino, segunda, ahora + std::chrono::milliseconds(999)).has_value());
  CHECK_FALSE(comprobaciones.espera_para(escucha.destino, segunda, ahora + seconds(1)).has_value());
}

TEST_CASE("CuatroALaVezPorDestino") {
  Escucha escucha;
  OpcionesDirectorio opciones;
  opciones.entre_conexiones_por_destino = seconds(0);
  Comprobaciones comprobaciones(huella_de(1), opciones);
  const Instante ahora = Reloj::now();
  for (std::uint8_t numero = 0; numero < 4; ++numero) {
    const auto pedido = pedido_de(static_cast<std::uint8_t>(20 + numero), escucha.destino, false, false);
    const Instante cuando = ahora + seconds(numero);
    CHECK_FALSE(comprobaciones.espera_para(escucha.destino, pedido, cuando).has_value());
    REQUIRE(comprobaciones.empezar(escucha.destino, pedido, cuando));
  }
  CHECK(comprobaciones.cuantas() == 4);
  const auto quinta = pedido_de(30, escucha.destino, false, true);
  const auto espera = comprobaciones.espera_para(escucha.destino, quinta, ahora + seconds(3));
  REQUIRE(espera.has_value());
  CHECK(*espera == ahora + opciones.plazo_de_comprobacion);
}

TEST_CASE("ProximoPlazoEsElVenceMasCercano") {
  Escucha escucha;
  OpcionesDirectorio opciones;
  opciones.entre_conexiones_por_destino = seconds(0);
  Comprobaciones comprobaciones(huella_de(1), opciones);
  CHECK_FALSE(comprobaciones.proximo_plazo().has_value());
  const Instante ahora = Reloj::now();
  REQUIRE(comprobaciones.empezar(escucha.destino, pedido_de(10, escucha.destino, false, false), ahora + seconds(3)));
  REQUIRE(comprobaciones.empezar(escucha.destino, pedido_de(11, escucha.destino, false, false), ahora));
  const auto plazo = comprobaciones.proximo_plazo();
  REQUIRE(plazo.has_value());
  CHECK(*plazo == ahora + opciones.plazo_de_comprobacion);
}

TEST_CASE("PonerEnPideEscrituraAntesDeConectar") {
  Escucha escucha;
  OpcionesDirectorio opciones;
  Comprobaciones comprobaciones(huella_de(1), opciones);
  relay::Listos listos;
  relay::vaciar(listos);
  comprobaciones.poner_en(listos);
  CHECK(listos.lectura.fd_count == 0);
  CHECK(listos.escritura.fd_count == 0);
  REQUIRE(comprobaciones.empezar(escucha.destino, pedido_de(10, escucha.destino, false, false), Reloj::now()));
  comprobaciones.poner_en(listos);
  CHECK(listos.lectura.fd_count == 1);
  CHECK(listos.escritura.fd_count == 1);
}

TEST_CASE("RelaysPropiosEnOtroPuertoNoCompartenTope") {
  Escucha mudo;
  Escucha sano;
  OpcionesDirectorio opciones;
  Comprobaciones comprobaciones(huella_de(1), opciones);
  const Instante ahora = Reloj::now();
  REQUIRE(comprobaciones.empezar(mudo.destino, pedido_de(10, mudo.destino, true, false), ahora));
  CHECK(comprobaciones.espera_para(mudo.destino, pedido_de(11, mudo.destino, true, false), ahora).has_value());
  const auto del_sano = pedido_de(12, sano.destino, true, false);
  CHECK_FALSE(comprobaciones.espera_para(sano.destino, del_sano, ahora).has_value());
  REQUIRE(comprobaciones.empezar(sano.destino, del_sano, ahora));
  CHECK(comprobaciones.cuantas() == 2);
}
