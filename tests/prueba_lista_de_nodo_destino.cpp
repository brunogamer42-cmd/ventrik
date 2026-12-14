#include <cstdint>
#include <string>

#include "lista_de_nodo_de_prueba.h"
#include "common/protocol/lista_de_nodo.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;
using namespace lista_de_nodo_de_prueba;

namespace {
FichaPublica directa_en(const char* donde) {
  auto publica = directorio_de_prueba::publica_directa();
  publica.directo = directorio_de_prueba::ip(donde);
  return publica;
}

FichaPublica relay_en(const Camino& camino) {
  auto publica = directorio_de_prueba::publica_por_relay();
  publica.relay->camino = camino;
  return publica;
}

FichaDeNodo guardada(std::uint8_t semilla, std::uint64_t fecha) {
  FichaDeNodo guardada;
  guardada.ficha.fecha = fecha;
  guardada.ficha.publica.huella = directorio_de_prueba::huella_de(semilla);
  return guardada;
}
}

TEST_CASE("DestinoDeNodoDirectoSinPuerto") {
  CHECK(destino_de(directa_en("203.0.113.5:7700"), false) == destino_de(directa_en("203.0.113.5:7701"), false));
  CHECK_FALSE(destino_de(directa_en("203.0.113.5:7700"), false) == destino_de(directa_en("203.0.113.9:7700"), false));
  CHECK(destino_de(directa_en("203.0.113.5:7700"), true) == destino_de(directa_en("203.0.113.9:7700"), true));
  CHECK_FALSE(destino_de(directa_en("203.0.113.5:7700"), true) == destino_de(directa_en("203.0.114.5:7700"), true));
  CHECK(destino_de(directa_en("203.0.113.5:7700"), false).nombre.empty());
}

TEST_CASE("DestinoDeNodoIpv6PorBarra64") {
  CHECK(destino_de(directa_en("[2001:db8:0:1::5]:7700"), false) ==
        destino_de(directa_en("[2001:db8:0:1::9]:7701"), false));
  CHECK_FALSE(destino_de(directa_en("[2001:db8:0:1::5]:7700"), false) ==
              destino_de(directa_en("[2001:db8:0:2::5]:7700"), false));
}

TEST_CASE("DestinoDeNodoRelayPorNombreEnMinuscula") {
  const auto a = destino_de(relay_en(directorio_de_prueba::camino_nombre("Relay.Ejemplo.COM", 7703)), false);
  const auto b = destino_de(relay_en(directorio_de_prueba::camino_nombre("relay.ejemplo.com", 7704)), true);
  CHECK(a.nombre == "relay.ejemplo.com");
  CHECK(a == b);
  CHECK(a.ip == ventrik::red::ClaveDeIp{});
}

TEST_CASE("DestinoDeNodoRelayPorIp") {
  CHECK(destino_de(relay_en(directorio_de_prueba::camino_ip("198.51.100.20:7703")), false) ==
        destino_de(directa_en("198.51.100.20:7700"), false));
  CHECK(destino_de(relay_en(directorio_de_prueba::camino_ip("198.51.100.20:7703")), true) ==
        destino_de(relay_en(directorio_de_prueba::camino_ip("198.51.100.77:7703")), true));
}

TEST_CASE("DestinoDeNodoSinDireccionVacio") {
  auto publica = directorio_de_prueba::publica_directa();
  publica.directo.reset();
  publica.relay.reset();
  CHECK(destino_de(publica, false) == DestinoDeNodo{});
}

TEST_CASE("VencerFichasDeNodoSoloLasVencidas") {
  ListaDeNodo lista;
  const auto vieja = guardada(1, kFecha);
  const auto nueva = guardada(2, kFecha + 100);
  lista.fichas[vieja.ficha.publica.huella] = vieja;
  lista.fichas[nueva.ficha.publica.huella] = nueva;
  vencer_fichas(lista, kFecha + 9000);
  CHECK(lista.fichas.size() == 2);
  vencer_fichas(lista, kFecha + 9001);
  CHECK(lista.fichas.size() == 1);
  CHECK(lista.fichas.count(nueva.ficha.publica.huella) == 1);
  CHECK(lista.cambio[vieja.ficha.publica.huella[0] >> 2]);
  vencer_fichas(lista, kFecha);
  CHECK(lista.fichas.size() == 1);
}
