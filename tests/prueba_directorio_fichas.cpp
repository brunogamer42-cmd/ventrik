#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "directorio_fichas_de_prueba.h"
#include "common/protocol/bytes.h"
#include "common/protocol/directorio_fichas.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;
using namespace directorio_de_prueba;

namespace {

ReglasDeEnlace con_esta_pc() {
  ReglasDeEnlace reglas;
  reglas.permitir_esta_pc = true;
  return reglas;
}

Bytes de_la_ficha(const Ficha& ficha) {
  return escrito(escribir_ficha, ficha);
}

Bytes cola_de(const Bytes& todo, std::size_t desde) {
  return Bytes(todo.begin() + static_cast<std::ptrdiff_t>(desde), todo.end());
}

Bytes camino_y_huella(const RelayDeFicha& relay) {
  Escritor escritor;
  escribir_camino(escritor, relay.camino);
  escritor.escribir_bytes(relay.huella);
  REQUIRE(escritor.ok());
  return escritor.datos();
}

void poner_u16_al_final(Bytes& bytes, std::uint16_t valor) {
  bytes[bytes.size() - 2] = static_cast<std::uint8_t>(valor & 0xFF);
  bytes[bytes.size() - 1] = static_cast<std::uint8_t>(valor >> 8);
}

}

TEST_CASE("FichaAnotadaDirectaIdaYVuelta") {
  const FichaAnotada anotada = anotada_directa();
  const Bytes bytes = escrito(escribir_ficha_anotada, anotada);
  const Bytes de_ficha = de_la_ficha(anotada.ficha);
  REQUIRE(bytes.size() == de_ficha.size() + 3);
  CHECK(Bytes(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(de_ficha.size())) == de_ficha);
  CHECK(cola_de(bytes, de_ficha.size()) == Bytes{1, 0x14, 0x1E});
  const auto leida = leido(leer_ficha_anotada, bytes);
  REQUIRE(leida);
  comparar(anotada.ficha, leida->ficha);
  CHECK(leida->puerto == 7700);
  CHECK_FALSE(leida->relay.has_value());
  CHECK(leida->ms_al_relay == kSinMedir);
  CHECK(es_ficha_anotada_aceptable(anotada, ReglasDeEnlace{}));
}

TEST_CASE("FichaAnotadaPorRelaySinPuerto") {
  const FichaAnotada anotada = anotada_por_relay();
  const Bytes bytes = escrito(escribir_ficha_anotada, anotada);
  const Bytes de_ficha = de_la_ficha(anotada.ficha);
  Bytes esperado = {2};
  const Bytes relay = camino_y_huella(*anotada.relay);
  esperado.insert(esperado.end(), relay.begin(), relay.end());
  esperado.push_back(42);
  esperado.push_back(0);
  CHECK(cola_de(bytes, de_ficha.size()) == esperado);
  const auto leida = leido(leer_ficha_anotada, bytes);
  REQUIRE(leida);
  CHECK(leida->puerto == 0);
  REQUIRE(leida->relay.has_value());
  CHECK(leida->relay->camino.nombre == "relay.ventrik.example");
  CHECK(leida->relay->camino.direccion.puerto == 7703);
  CHECK(leida->relay->huella == huella_de(100));
  CHECK(leida->ms_al_relay == 42);
  CHECK(es_ficha_anotada_aceptable(anotada, ReglasDeEnlace{}));
}

TEST_CASE("FichaAnotadaConPuertoYRelayNoPasa") {
  FichaAnotada mala = anotada_por_relay();
  mala.puerto = 7700;
  CHECK(falla_al_escribir(escribir_ficha_anotada, mala));
  CHECK_FALSE(es_ficha_anotada_aceptable(mala, ReglasDeEnlace{}));
  FichaAnotada ninguna = anotada_directa();
  ninguna.puerto = 0;
  CHECK(falla_al_escribir(escribir_ficha_anotada, ninguna));
  CHECK_FALSE(es_ficha_anotada_aceptable(ninguna, ReglasDeEnlace{}));
  Bytes bytes = escrito(escribir_ficha_anotada, anotada_directa());
  const std::size_t donde = de_la_ficha(anotada_directa().ficha).size();
  for (const std::uint8_t camino : {std::uint8_t{0}, std::uint8_t{3}, std::uint8_t{255}}) {
    bytes[donde] = camino;
    CHECK_FALSE(leido(leer_ficha_anotada, bytes));
  }
  Bytes de_mas = escrito(escribir_ficha_anotada, anotada_directa());
  de_mas.push_back(0);
  CHECK_FALSE(leido(leer_ficha_anotada, de_mas));
  FichaAnotada sin_medir_directa = anotada_directa();
  sin_medir_directa.ms_al_relay = 10;
  CHECK(falla_al_escribir(escribir_ficha_anotada, sin_medir_directa));
}

TEST_CASE("FichaAnotadaConRelayEnLoopbackNoEsAceptable") {
  FichaAnotada anotada = anotada_por_relay();
  anotada.relay = relay_de_ficha_por_ip("127.0.0.1:7703");
  const Bytes bytes = escrito(escribir_ficha_anotada, anotada);
  CHECK(leido(leer_ficha_anotada, bytes));
  CHECK_FALSE(es_ficha_anotada_aceptable(anotada, ReglasDeEnlace{}));
  CHECK(es_ficha_anotada_aceptable(anotada, con_esta_pc()));
  for (const char* privada : {"192.168.1.5:7703", "10.0.0.5:7703", "100.64.0.9:7703", "169.254.3.3:7703"}) {
    anotada.relay = relay_de_ficha_por_ip(privada);
    CHECK_FALSE(es_ficha_anotada_aceptable(anotada, ReglasDeEnlace{}));
  }
  anotada.relay = relay_de_ficha_por_ip("203.0.113.20:7703");
  CHECK(es_ficha_anotada_aceptable(anotada, ReglasDeEnlace{}));
  anotada.relay = relay_de_ficha_por_nombre();
  CHECK(es_ficha_anotada_aceptable(anotada, ReglasDeEnlace{}));
}

TEST_CASE("FichaPublicaPorRelayNoLlevaIp") {
  const FichaPublica publica = publica_por_relay();
  const Bytes bytes = escrito(escribir_ficha_publica, publica);
  const Bytes de_ficha = de_la_ficha(publica.ficha);
  const Bytes relay = camino_y_huella(*publica.relay);
  CHECK(bytes.size() == 32 + 2 + de_ficha.size() + 1 + relay.size() + 2);
  CHECK(bytes[32 + 2 + de_ficha.size()] == 2);
  const auto leida = leido(leer_ficha_publica, bytes);
  REQUIRE(leida);
  CHECK_FALSE(leida->directo.has_value());
  REQUIRE(leida->relay.has_value());
  CHECK(leida->huella == huella_de(2));
  CHECK(leida->version_de_protocolo == 12);
  CHECK(leida->ms_al_relay == 42);
  comparar(publica.ficha, leida->ficha);
  FichaPublica con_las_dos = publica;
  con_las_dos.directo = ip("203.0.113.10:7700");
  CHECK(falla_al_escribir(escribir_ficha_publica, con_las_dos));
  CHECK_FALSE(es_ficha_publica_aceptable(con_las_dos, ReglasDeEnlace{}));
  FichaPublica con_ninguna = publica;
  con_ninguna.relay.reset();
  CHECK(falla_al_escribir(escribir_ficha_publica, con_ninguna));
  CHECK_FALSE(es_ficha_publica_aceptable(con_ninguna, ReglasDeEnlace{}));
  const FichaPublica directa = publica_directa();
  const auto directa_leida = leido(leer_ficha_publica, escrito(escribir_ficha_publica, directa));
  REQUIRE(directa_leida);
  REQUIRE(directa_leida->directo.has_value());
  CHECK(directa_leida->directo->ipv4 == directa.directo->ipv4);
  CHECK(directa_leida->directo->puerto == 7700);
  CHECK_FALSE(directa_leida->relay.has_value());
  CHECK(directa_leida->ms_al_relay == kSinMedir);
}

TEST_CASE("FichaPublicaConIpPrivadaNoPasa") {
  FichaPublica publica = publica_directa();
  CHECK(es_ficha_publica_aceptable(publica, ReglasDeEnlace{}));
  for (const char* privada : {"192.168.1.5:7700", "10.0.0.1:7700", "172.16.4.4:7700", "100.64.0.1:7700",
                              "169.254.1.1:7700", "127.0.0.1:7700", "[::1]:7700"}) {
    publica.directo = ip(privada);
    CHECK_FALSE(es_ficha_publica_aceptable(publica, ReglasDeEnlace{}));
  }
}

TEST_CASE("FichaPublicaConRelayEnLoopbackNoPasa") {
  FichaPublica publica = publica_por_relay();
  for (const char* mala : {"127.0.0.1:7703", "10.0.0.5:7703", "192.168.0.2:7703"}) {
    publica.relay = relay_de_ficha_por_ip(mala);
    CHECK_FALSE(es_ficha_publica_aceptable(publica, ReglasDeEnlace{}));
  }
  publica.relay = relay_de_ficha_por_ip("127.0.0.1:7703");
  CHECK(es_ficha_publica_aceptable(publica, con_esta_pc()));
  publica.relay = relay_de_ficha_por_ip("203.0.113.20:7703");
  CHECK(es_ficha_publica_aceptable(publica, ReglasDeEnlace{}));
  publica.relay = relay_de_ficha_por_nombre();
  CHECK(es_ficha_publica_aceptable(publica, ReglasDeEnlace{}));
}

TEST_CASE("FichaPublicaEnLoopbackPasaConPermiso") {
  FichaPublica publica = publica_directa();
  publica.directo = ip("127.0.0.1:7700");
  CHECK_FALSE(es_ficha_publica_aceptable(publica, ReglasDeEnlace{}));
  CHECK(es_ficha_publica_aceptable(publica, con_esta_pc()));
  const Bytes bytes = escrito(escribir_ficha_publica, publica);
  const auto leida = leido(leer_ficha_publica, bytes);
  REQUIRE(leida);
  CHECK(escrito(escribir_ficha_publica, *leida) == bytes);
}

TEST_CASE("FichaPublicaMasGrandeMide3576") {
  const FichaPublica publica = publica_maxima();
  const Bytes bytes = escrito(escribir_ficha_publica, publica);
  CHECK(bytes.size() == 3576);
  CHECK(bytes.size() <= ventrik::protocolo::kMaximoBytesFicha);
  const auto leida = leido(leer_ficha_publica, bytes);
  REQUIRE(leida);
  comparar(publica.ficha, leida->ficha);
  CHECK(leida->relay->camino.nombre == nombre_de_host_maximo());
  CHECK(escrito(escribir_ficha_anotada, anotada_maxima()).size() == 3542);
  CHECK(es_ficha_publica_aceptable(publica, ReglasDeEnlace{}));
}

TEST_CASE("MsAlRelayFueraDeTope") {
  FichaAnotada anotada = anotada_por_relay();
  for (const std::uint16_t bueno : {std::uint16_t{0}, std::uint16_t{1}, std::uint16_t{5000}, std::uint16_t{0xFFFF}}) {
    anotada.ms_al_relay = bueno;
    CHECK(leido(leer_ficha_anotada, escrito(escribir_ficha_anotada, anotada)));
  }
  for (const std::uint16_t malo : {std::uint16_t{5001}, std::uint16_t{60000}, std::uint16_t{0xFFFE}}) {
    anotada.ms_al_relay = malo;
    CHECK(falla_al_escribir(escribir_ficha_anotada, anotada));
    CHECK_FALSE(es_ficha_anotada_aceptable(anotada, ReglasDeEnlace{}));
  }
  anotada.ms_al_relay = 100;
  Bytes bytes = escrito(escribir_ficha_anotada, anotada);
  poner_u16_al_final(bytes, 5001);
  CHECK_FALSE(leido(leer_ficha_anotada, bytes));
  poner_u16_al_final(bytes, 5000);
  CHECK(leido(leer_ficha_anotada, bytes));
  FichaPublica publica = publica_por_relay();
  Bytes bytes_publica = escrito(escribir_ficha_publica, publica);
  poner_u16_al_final(bytes_publica, 5001);
  CHECK_FALSE(leido(leer_ficha_publica, bytes_publica));
  publica.ms_al_relay = 5001;
  CHECK(falla_al_escribir(escribir_ficha_publica, publica));
  CHECK_FALSE(es_ficha_publica_aceptable(publica, ReglasDeEnlace{}));
}

TEST_CASE("PuertoMenorA1024NoPasa") {
  FichaAnotada anotada = anotada_directa();
  anotada.puerto = 1023;
  CHECK(falla_al_escribir(escribir_ficha_anotada, anotada));
  CHECK_FALSE(es_ficha_anotada_aceptable(anotada, ReglasDeEnlace{}));
  anotada.puerto = 1024;
  Bytes bytes = escrito(escribir_ficha_anotada, anotada);
  CHECK(leido(leer_ficha_anotada, bytes));
  poner_u16_al_final(bytes, 1023);
  CHECK_FALSE(leido(leer_ficha_anotada, bytes));
  FichaPublica publica = publica_directa();
  publica.directo = ip("203.0.113.10:1023");
  CHECK(falla_al_escribir(escribir_ficha_publica, publica));
  CHECK_FALSE(es_ficha_publica_aceptable(publica, ReglasDeEnlace{}));
  publica.directo = ip("203.0.113.10:1024");
  Bytes bytes_publica = escrito(escribir_ficha_publica, publica);
  CHECK(leido(leer_ficha_publica, bytes_publica));
  poner_u16_al_final(bytes_publica, 1023);
  CHECK_FALSE(leido(leer_ficha_publica, bytes_publica));
  FichaPublica relay_bajo = publica_por_relay();
  relay_bajo.relay = relay_de_ficha_por_ip("203.0.113.20:1023");
  CHECK_FALSE(es_ficha_publica_aceptable(relay_bajo, ReglasDeEnlace{}));
}

TEST_CASE("RelayPorNombreConPuertoBajoNoPasa") {
  FichaPublica publica = publica_por_relay();
  publica.relay = relay_de_ficha_por_nombre();
  FichaAnotada anotada = anotada_por_relay();
  anotada.relay = relay_de_ficha_por_nombre();
  for (const std::uint16_t puerto : {std::uint16_t{0}, std::uint16_t{25}, std::uint16_t{1023}}) {
    publica.relay->camino.direccion.puerto = puerto;
    anotada.relay->camino.direccion.puerto = puerto;
    CHECK_FALSE(es_ficha_publica_aceptable(publica, ReglasDeEnlace{}));
    CHECK_FALSE(es_ficha_anotada_aceptable(anotada, ReglasDeEnlace{}));
  }
  publica.relay->camino.direccion.puerto = 1024;
  anotada.relay->camino.direccion.puerto = 1024;
  CHECK(es_ficha_publica_aceptable(publica, ReglasDeEnlace{}));
  CHECK(es_ficha_anotada_aceptable(anotada, ReglasDeEnlace{}));
}
