#include <winsock2.h>
#include <windows.h>

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <gsl/gsl>

#include "caminos_de_prueba.h"
#include "directorio_fichas_de_prueba.h"
#include "directory/libro_piezas.h"
#include <doctest/doctest.h>

namespace {

using namespace ventrik;
using namespace ventrik::directorio;
using caminos_de_prueba::camino_ip;
using caminos_de_prueba::camino_nombre;
using caminos_de_prueba::huella_de;
using caminos_de_prueba::ip;
using protocolo::EnlaceDeRelay;
using protocolo::FichaAnotada;
using protocolo::MotivoDirectorio;
using protocolo::RelayDeFicha;

const std::vector<red::Subred> kSinRedes;
const std::vector<EnlaceDeRelay> kSinRelays;

red::Subred subred(const char* base, std::uint8_t prefijo) {
  red::Subred subred;
  subred.direccion = ip(base);
  subred.prefijo = prefijo;
  return subred;
}

DondeEstoy donde_con(const std::vector<red::Subred>& redes, const std::vector<EnlaceDeRelay>& relays,
                     const char* publica, bool esperando = false) {
  DondeEstoy donde;
  if (publica != nullptr) donde.ip_publica = ip(publica);
  donde.esperando_ip_publica = esperando;
  donde.redes = gsl::span<const red::Subred>(redes);
  donde.relays_propios = gsl::span<const EnlaceDeRelay>(relays);
  return donde;
}

FichaAnotada directa(std::uint16_t puerto) {
  FichaAnotada ficha = directorio_de_prueba::anotada_directa();
  ficha.puerto = puerto;
  return ficha;
}

FichaAnotada por_relay(const protocolo::Camino& camino, int semilla) {
  FichaAnotada ficha = directorio_de_prueba::anotada_por_relay();
  RelayDeFicha relay;
  relay.camino = camino;
  relay.huella = huella_de(static_cast<std::uint8_t>(semilla));
  ficha.relay = relay;
  return ficha;
}

void esperar_negativa(const Eleccion& eleccion, MotivoDirectorio motivo) {
  REQUIRE(eleccion.negativa.has_value());
  CHECK(eleccion.negativa->motivo == motivo);
  CHECK_FALSE(eleccion.directo.has_value());
  CHECK_FALSE(eleccion.relay.has_value());
}

}

TEST_CASE("AnotacionDesdeLaPropiaRedUsaLaIpPublica") {
  const std::vector<red::Subred> redes = {subred("192.168.1.0:7700", 24)};
  const DondeEstoy donde = donde_con(redes, kSinRelays, "203.0.113.9:7700");
  const Eleccion de_la_lan = elegir_camino(directa(7710), ip("192.168.1.20:50000"), donde);
  CHECK_FALSE(de_la_lan.negativa.has_value());
  REQUIRE(de_la_lan.directo.has_value());
  CHECK(de_la_lan.directo->ipv4 == ip("203.0.113.9:7710").ipv4);
  CHECK(de_la_lan.directo->puerto == 7710);
  CHECK(protocolo::es_direccion_aceptable(*de_la_lan.directo, protocolo::ReglasDeEnlace{}));
  CHECK(de_la_lan.para_comprobar.tipo == protocolo::TipoDeCamino::ipv4);
  CHECK(de_la_lan.para_comprobar.direccion == ip("192.168.1.20:7710"));
  CHECK(de_la_lan.propia);
  CHECK_FALSE(de_la_lan.por_relay);
  CHECK_FALSE(de_la_lan.relay.has_value());
  const Eleccion de_esta_pc = elegir_camino(directa(7710), ip("127.0.0.1:50000"), donde);
  CHECK_FALSE(de_esta_pc.negativa.has_value());
  REQUIRE(de_esta_pc.directo.has_value());
  CHECK(*de_esta_pc.directo == ip("203.0.113.9:7710"));
  CHECK(de_esta_pc.para_comprobar.direccion == ip("127.0.0.1:7710"));
  CHECK(de_esta_pc.propia);
}

TEST_CASE("PropiaSinDireccionPublicaNoPermitido") {
  const std::vector<red::Subred> redes = {subred("192.168.1.0:7700", 24)};
  const DondeEstoy sin_nada = donde_con(redes, kSinRelays, nullptr);
  for (const char* origen : {"127.0.0.1:50000", "192.168.1.20:50000"}) {
    const Eleccion eleccion = elegir_camino(directa(7700), ip(origen), sin_nada);
    esperar_negativa(eleccion, MotivoDirectorio::no_permitido);
    CHECK(eleccion.negativa->segundos == 600);
    CHECK(eleccion.propia);
  }
}

TEST_CASE("PropiaConNombreSinResolverEsperaDiez") {
  const std::vector<red::Subred> redes = {subred("192.168.1.0:7700", 24)};
  const DondeEstoy esperando = donde_con(redes, kSinRelays, nullptr, true);
  const Eleccion eleccion = elegir_camino(directa(7700), ip("127.0.0.1:50000"), esperando);
  esperar_negativa(eleccion, MotivoDirectorio::no_permitido);
  CHECK(eleccion.negativa->segundos == 10);
  CHECK(eleccion.propia);
}

TEST_CASE("DirectoIpv6EsFichaInvalida") {
  red::Direccion origen;
  origen.familia = red::Familia::ipv6;
  origen.puerto = 50000;
  origen.ipv6 = {0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x05};
  const DondeEstoy donde = donde_con(kSinRedes, kSinRelays, "203.0.113.9:7700");
  esperar_negativa(elegir_camino(directa(7700), origen, donde), MotivoDirectorio::ficha_invalida);
}

TEST_CASE("DirectoMapeadoIpv4SeTrataComoIpv4") {
  red::Direccion origen;
  origen.familia = red::Familia::ipv6;
  origen.puerto = 50000;
  origen.ipv6 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF, 203, 0, 113, 7};
  const DondeEstoy donde = donde_con(kSinRedes, kSinRelays, "203.0.113.9:7700");
  const Eleccion eleccion = elegir_camino(directa(7700), origen, donde);
  CHECK_FALSE(eleccion.negativa.has_value());
  REQUIRE(eleccion.directo.has_value());
  CHECK(eleccion.directo->ipv4 == ip("203.0.113.7:7700").ipv4);
  CHECK(eleccion.directo->puerto == 7700);
}

TEST_CASE("DirectoCgnatEsFichaInvalida") {
  const std::vector<red::Subred> redes = {subred("192.168.1.0:7700", 24)};
  const DondeEstoy donde = donde_con(redes, kSinRelays, "203.0.113.9:7700");
  for (const char* origen : {"100.64.1.5:50000", "100.127.255.1:50000", "169.254.3.4:50000"}) {
    const Eleccion eleccion = elegir_camino(directa(7700), ip(origen), donde);
    esperar_negativa(eleccion, MotivoDirectorio::ficha_invalida);
    CHECK_FALSE(eleccion.rehacer_redes);
  }
}

TEST_CASE("PrivadaQueNoEsDeLaCasaRehaceLasRedes") {
  const std::vector<red::Subred> redes = {subred("192.168.1.0:7700", 24)};
  const DondeEstoy donde = donde_con(redes, kSinRelays, "203.0.113.9:7700");
  for (const char* origen : {"10.0.0.7:50000", "172.16.4.4:50000", "192.168.2.9:50000"}) {
    const Eleccion eleccion = elegir_camino(directa(7700), ip(origen), donde);
    esperar_negativa(eleccion, MotivoDirectorio::no_permitido);
    CHECK(eleccion.negativa->segundos == 60);
    CHECK(eleccion.rehacer_redes);
    CHECK_FALSE(eleccion.propia);
  }
  const Eleccion de_la_casa = elegir_camino(directa(7700), ip("192.168.1.9:50000"), donde);
  CHECK_FALSE(de_la_casa.negativa.has_value());
  CHECK_FALSE(de_la_casa.rehacer_redes);
  CHECK(de_la_casa.propia);
}

TEST_CASE("DirectaPublicaSePublicaTalCual") {
  const std::vector<red::Subred> redes = {subred("192.168.1.0:7700", 24)};
  const DondeEstoy donde = donde_con(redes, kSinRelays, "203.0.113.9:7700");
  const Eleccion eleccion = elegir_camino(directa(7712), ip("203.0.113.50:50000"), donde);
  CHECK_FALSE(eleccion.negativa.has_value());
  REQUIRE(eleccion.directo.has_value());
  CHECK(*eleccion.directo == ip("203.0.113.50:7712"));
  CHECK(eleccion.para_comprobar.tipo == protocolo::TipoDeCamino::ipv4);
  CHECK(eleccion.para_comprobar.direccion == ip("203.0.113.50:7712"));
  CHECK_FALSE(eleccion.propia);
  CHECK_FALSE(eleccion.por_relay);
  CHECK_FALSE(eleccion.rehacer_redes);
}

TEST_CASE("DirectaConPuertoBajoEsFichaInvalida") {
  const DondeEstoy donde = donde_con(kSinRedes, kSinRelays, "203.0.113.9:7700");
  esperar_negativa(elegir_camino(directa(80), ip("203.0.113.50:50000"), donde), MotivoDirectorio::ficha_invalida);
}

TEST_CASE("RelayPropioSeCompruebaPorAdentro") {
  EnlaceDeRelay enlace;
  enlace.camino = camino_ip("203.0.113.9:7799");
  enlace.huella = huella_de(50);
  const std::vector<EnlaceDeRelay> relays = {enlace};
  const DondeEstoy donde = donde_con(kSinRedes, relays, "203.0.113.9:7700");
  const Eleccion eleccion =
      elegir_camino(por_relay(camino_nombre("otro.relay.example", 7703), 50), ip("203.0.113.30:50000"), donde);
  CHECK_FALSE(eleccion.negativa.has_value());
  CHECK(eleccion.por_relay);
  CHECK(eleccion.relay_propio);
  CHECK(eleccion.para_comprobar.tipo == protocolo::TipoDeCamino::ipv4);
  CHECK(eleccion.para_comprobar.direccion == ip("127.0.0.1:7799"));
}

TEST_CASE("RelayPropioSalePublicadoConSuEnlace") {
  EnlaceDeRelay enlace;
  enlace.camino = camino_ip("203.0.113.9:7703");
  enlace.huella = huella_de(51);
  const std::vector<EnlaceDeRelay> relays = {enlace};
  const std::vector<red::Subred> redes = {subred("192.168.1.0:7700", 24)};
  const DondeEstoy donde = donde_con(redes, relays, "203.0.113.9:7700");
  const Eleccion eleccion =
      elegir_camino(por_relay(camino_nombre("otro.relay.example", 7703), 51), ip("192.168.1.20:50000"), donde);
  CHECK_FALSE(eleccion.negativa.has_value());
  REQUIRE(eleccion.relay.has_value());
  CHECK_FALSE(eleccion.directo.has_value());
  CHECK(eleccion.relay->huella == enlace.huella);
  CHECK(eleccion.relay->camino.tipo == enlace.camino.tipo);
  CHECK(eleccion.relay->camino.direccion == enlace.camino.direccion);
  CHECK(eleccion.relay->camino.nombre == enlace.camino.nombre);
  CHECK(eleccion.relay_propio);
  CHECK(eleccion.propia);
}

TEST_CASE("RelayAjenoEnLoopbackNoPasa") {
  const std::vector<red::Subred> redes = {subred("192.168.1.0:7700", 24)};
  const DondeEstoy donde = donde_con(redes, kSinRelays, "203.0.113.9:7700");
  const protocolo::Camino malos[] = {camino_ip("127.0.0.1:7703"), camino_ip("192.168.1.5:7703"),
                                     camino_ip("100.64.1.5:7703"), camino_nombre("relay.ventrik.example", 80)};
  for (const protocolo::Camino& camino : malos) {
    esperar_negativa(elegir_camino(por_relay(camino, 60), ip("203.0.113.30:50000"), donde),
                     MotivoDirectorio::ficha_invalida);
  }
}

TEST_CASE("RelayDeLaCasaSinOpcionNoPermitido") {
  const DondeEstoy sin_opcion = donde_con(kSinRedes, kSinRelays, "203.0.113.9:7700");
  const Eleccion negada =
      elegir_camino(por_relay(camino_ip("203.0.113.9:7703"), 61), ip("203.0.113.30:50000"), sin_opcion);
  esperar_negativa(negada, MotivoDirectorio::no_permitido);
  CHECK(negada.negativa->segundos == 600);
  EnlaceDeRelay enlace;
  enlace.camino = camino_ip("203.0.113.9:7703");
  enlace.huella = huella_de(61);
  const std::vector<EnlaceDeRelay> relays = {enlace};
  const DondeEstoy con_opcion = donde_con(kSinRedes, relays, "203.0.113.9:7700");
  const Eleccion permitida =
      elegir_camino(por_relay(camino_ip("203.0.113.9:7703"), 61), ip("203.0.113.30:50000"), con_opcion);
  CHECK_FALSE(permitida.negativa.has_value());
  CHECK(permitida.relay_propio);
  const Eleccion de_otro =
      elegir_camino(por_relay(camino_ip("203.0.113.77:7703"), 62), ip("203.0.113.30:50000"), sin_opcion);
  CHECK_FALSE(de_otro.negativa.has_value());
}

TEST_CASE("FichaPorRelaySinIpEnLaPublica") {
  const std::vector<red::Subred> redes = {subred("192.168.1.0:7700", 24)};
  const DondeEstoy donde = donde_con(redes, kSinRelays, "203.0.113.9:7700");
  const protocolo::Camino camino = camino_nombre("relay.ventrik.example", 7703);
  for (const char* origen : {"203.0.113.30:50000", "192.168.1.20:50000"}) {
    const Eleccion eleccion = elegir_camino(por_relay(camino, 70), ip(origen), donde);
    CHECK_FALSE(eleccion.negativa.has_value());
    CHECK_FALSE(eleccion.directo.has_value());
    REQUIRE(eleccion.relay.has_value());
    CHECK(eleccion.relay->huella == huella_de(70));
    CHECK(eleccion.relay->camino.tipo == protocolo::TipoDeCamino::nombre);
    CHECK(eleccion.relay->camino.nombre == "relay.ventrik.example");
    CHECK(eleccion.por_relay);
    CHECK_FALSE(eleccion.relay_propio);
    CHECK(eleccion.para_comprobar.nombre == "relay.ventrik.example");
  }
  const Eleccion de_la_lan = elegir_camino(por_relay(camino, 70), ip("192.168.1.20:50000"), donde);
  CHECK(de_la_lan.propia);
}
