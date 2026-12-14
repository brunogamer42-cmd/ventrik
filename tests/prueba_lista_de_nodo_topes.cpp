#include <cstddef>
#include <cstdint>
#include <string>

#include "directorio_fichas_de_prueba.h"
#include "common/protocol/lista_de_nodo.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;

namespace {
FichaPublica directa(std::uint8_t semilla, const char* donde) {
  auto publica = directorio_de_prueba::publica_directa();
  publica.huella = directorio_de_prueba::huella_de(semilla);
  publica.directo = directorio_de_prueba::ip(donde);
  return publica;
}

FichaPublica por_relay(std::uint8_t semilla, std::uint8_t relay, const std::string& camino) {
  auto publica = directorio_de_prueba::publica_por_relay();
  publica.huella = directorio_de_prueba::huella_de(semilla);
  publica.relay->huella = directorio_de_prueba::huella_de(relay);
  publica.relay->camino = directorio_de_prueba::camino_nombre(camino, 7703);
  return publica;
}

void poner(ListaDeNodo& lista, const FichaPublica& publica, EstadoDeFicha estado = EstadoDeFicha::comprobada) {
  FichaDeNodo guardada;
  guardada.ficha.publica = publica;
  guardada.comprobacion = estado;
  lista.fichas[publica.huella] = guardada;
}

std::string en(const char* red, int ultimo) {
  return std::string(red) + std::to_string(ultimo) + ":7700";
}
}

TEST_CASE("TopesDeFichaCuatroPorIpSinPuerto") {
  ListaDeNodo lista;
  for (int i = 0; i < 4; ++i) {
    poner(lista, directa(static_cast<std::uint8_t>(i), ("203.0.113.5:" + std::to_string(7700 + i)).c_str()));
  }
  CHECK(topes_de_ficha(lista, directa(100, "203.0.113.5:9000")) == Admision::tope_por_ip);
  CHECK(topes_de_ficha(lista, directa(100, "203.0.113.6:7700")) == Admision::nueva);
}

TEST_CASE("TopesDeFichaOchoPorRed") {
  ListaDeNodo lista;
  for (int i = 0; i < 8; ++i) {
    poner(lista, directa(static_cast<std::uint8_t>(i), en("203.0.113.", i + 1).c_str()));
  }
  CHECK(topes_de_ficha(lista, directa(100, "203.0.113.200:7700")) == Admision::tope_por_red);
  CHECK(topes_de_ficha(lista, directa(100, "203.0.114.200:7700")) == Admision::nueva);
}

TEST_CASE("TopesDeFichaListaLlenaSalvoRenovacion") {
  ListaDeNodo lista;
  lista.topes.fichas = 3;
  poner(lista, directa(0, "203.0.113.1:7700"));
  poner(lista, directa(40, "198.51.100.1:7700"));
  poner(lista, directa(80, "192.0.2.1:7700"));
  CHECK(topes_de_ficha(lista, directa(120, "203.0.114.1:7700")) == Admision::lista_llena);
  CHECK(topes_de_ficha(lista, directa(40, "198.51.100.1:7701")) == Admision::nueva);
}

TEST_CASE("TopesDeFichaCajonLleno") {
  ListaDeNodo lista;
  lista.topes.por_cajon = 2;
  poner(lista, directa(0, "203.0.113.1:7700"));
  poner(lista, directa(1, "198.51.100.1:7700"));
  CHECK(topes_de_ficha(lista, directa(2, "192.0.2.1:7700")) == Admision::cajon_lleno);
  CHECK(topes_de_ficha(lista, directa(4, "192.0.2.1:7700")) == Admision::nueva);
}

TEST_CASE("TopesDeFichaLasQueFallaronNoCuentan") {
  ListaDeNodo lista;
  lista.topes.fichas = 2;
  for (int i = 0; i < 6; ++i) {
    poner(lista, directa(static_cast<std::uint8_t>(i), "203.0.113.5:7700"), EstadoDeFicha::fallo);
  }
  CHECK(topes_de_ficha(lista, directa(100, "203.0.113.5:7700")) == Admision::nueva);
  poner(lista, directa(50, "198.51.100.1:7700"), EstadoDeFicha::sin_comprobar);
  poner(lista, directa(60, "192.0.2.1:7700"));
  CHECK(topes_de_ficha(lista, directa(100, "203.0.113.5:7700")) == Admision::lista_llena);
}

TEST_CASE("TopesDeFichaRelayPorHuellaYPorCamino") {
  ListaDeNodo lista;
  lista.topes.por_relay = 2;
  poner(lista, por_relay(0, 200, "uno.ventrik.example"));
  poner(lista, por_relay(1, 200, "dos.ventrik.example"));
  CHECK(topes_de_ficha(lista, por_relay(100, 200, "tres.ventrik.example")) == Admision::tope_por_relay);
  poner(lista, por_relay(40, 201, "cuatro.ventrik.example"));
  poner(lista, por_relay(41, 202, "cuatro.ventrik.example"));
  CHECK(topes_de_ficha(lista, por_relay(100, 203, "cuatro.ventrik.example")) == Admision::tope_por_relay);
  CHECK(topes_de_ficha(lista, por_relay(100, 203, "cinco.ventrik.example")) == Admision::nueva);
}

TEST_CASE("TopesDeFichaDirectaYRelayNoSeMezclan") {
  ListaDeNodo lista;
  lista.topes.por_relay = 1;
  for (int i = 0; i < 4; ++i) {
    poner(lista, directa(static_cast<std::uint8_t>(i), "198.51.100.20:7700"));
  }
  CHECK(topes_de_ficha(lista, por_relay(100, 200, "relay.ventrik.example")) == Admision::nueva);
  poner(lista, por_relay(50, 200, "relay.ventrik.example"));
  CHECK(topes_de_ficha(lista, directa(100, "198.51.100.21:7700")) == Admision::nueva);
}

TEST_CASE("TopesDeFichaRelayCuentaHuellaYCaminoPorSeparado") {
  ListaDeNodo lista;
  lista.topes.por_relay = 2;
  poner(lista, por_relay(0, 200, "uno.ventrik.example"));
  poner(lista, por_relay(1, 201, "dos.ventrik.example"));
  CHECK(topes_de_ficha(lista, por_relay(100, 200, "dos.ventrik.example")) == Admision::nueva);
}
