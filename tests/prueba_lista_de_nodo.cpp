#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>

#include "lista_de_nodo_de_prueba.h"
#include "common/protocol/lista_de_nodo.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;
using namespace lista_de_nodo_de_prueba;

namespace {
EstadoDeFicha estado_de(const ListaDeNodo& lista, const FichaFirmada& ficha) {
  return lista.fichas.at(ficha.publica.huella).comprobacion;
}
}

TEST_CASE("ListaDeNodoFichasEnMasaDesdeUnaIpChocanConElTope") {
  ListaDeNodo lista;
  for (std::size_t i = 0; i < 4; ++i) {
    CHECK(admitir(lista, directa(i, en("203.0.113.", 10, 7700 + static_cast<int>(i)))) == Admision::nueva);
  }
  CHECK(admitir(lista, directa(4, en("203.0.113.", 10, 7704))) == Admision::tope_por_ip);
  CHECK(lista.fichas.size() == 4);
  CHECK(admitir(lista, directa(5, en("203.0.113.", 11))) == Admision::nueva);
}

TEST_CASE("ListaDeNodoNueveDeUnaRedNoEntran") {
  ListaDeNodo lista;
  for (std::size_t i = 0; i < 8; ++i) {
    CHECK(admitir(lista, directa(i, en("203.0.113.", 1 + static_cast<int>(i)))) == Admision::nueva);
  }
  CHECK(admitir(lista, directa(8, en("203.0.113.", 9))) == Admision::tope_por_red);
  CHECK(admitir(lista, directa(9, en("198.51.100.", 9))) == Admision::nueva);
  CHECK(lista.fichas.size() == 9);
}

TEST_CASE("ListaDeNodoMilFichasDeUnaRedPorCajonChocanConElTope") {
  ListaDeNodo lista;
  for (std::size_t i = 0; i < 8; ++i) {
    const std::string quien = en("192.0.2.", 1 + static_cast<int>(i));
    CHECK(admitir(lista, directa(i, en("203.0.113.", 20 + static_cast<int>(i))), quien.c_str()) == Admision::nueva);
  }
  CHECK(admitir(lista, directa(8, en("203.0.113.", 30)), "198.51.100.50:7700") == Admision::tope_por_red);
  CHECK(lista.fichas.size() == 8);
}

TEST_CASE("ListaDeNodoTreintaYTresPorUnRelayNoEntran") {
  ListaDeNodo lista;
  for (std::size_t i = 0; i < 32; ++i) {
    CHECK(admitir(lista, por_relay(i, 100, "relay.ventrik.example")) == Admision::nueva);
  }
  CHECK(admitir(lista, por_relay(32, 100, "relay.ventrik.example")) == Admision::tope_por_relay);
  CHECK(admitir(lista, por_relay(33, 100, "otro.ventrik.example")) == Admision::tope_por_relay);
  CHECK(lista.fichas.size() == 32);
}

TEST_CASE("ListaDeNodoRelaysInventadosConElMismoCaminoChocanConElTope") {
  ListaDeNodo lista;
  for (std::size_t i = 0; i < 32; ++i) {
    CHECK(admitir(lista, por_relay(i, static_cast<std::uint8_t>(10 + i), "relay.ventrik.example")) == Admision::nueva);
  }
  CHECK(admitir(lista, por_relay(32, 99, "relay.ventrik.example")) == Admision::tope_por_relay);
  CHECK(admitir(lista, por_relay(33, 200, "otro.ventrik.example")) == Admision::nueva);
  CHECK(lista.fichas.size() == 33);
}

TEST_CASE("ListaDeNodoTopeDeDosMilFichas") {
  ListaDeNodo lista;
  lista.topes.fichas = 3;
  for (std::size_t i = 0; i < 3; ++i) {
    CHECK(admitir(lista, directa(i, en("203.0.113.", 1 + static_cast<int>(i)))) == Admision::nueva);
  }
  CHECK(admitir(lista, directa(3, en("198.51.100.", 1))) == Admision::lista_llena);
  CHECK(admitir(lista, directa(0, en("203.0.113.", 1), kFecha + 60)) == Admision::renovada);
  CHECK(lista.fichas.size() == 3);
}

TEST_CASE("ListaDeNodoCajonLlenoNoEntra") {
  ListaDeNodo lista;
  lista.topes.por_cajon = 1;
  const auto primera = directa(0, en("203.0.113.", 1));
  CHECK(admitir(lista, primera) == Admision::nueva);
  auto otra = directa(1, en("198.51.100.", 1));
  otra.publica.huella = primera.publica.huella;
  otra.publica.huella[31] = static_cast<std::uint8_t>(otra.publica.huella[31] ^ 1);
  CHECK(admitir(lista, otra) == Admision::cajon_lleno);
  lista.topes.por_cajon = 2;
  CHECK(admitir(lista, otra) == Admision::invalida);
  CHECK(lista.fichas.size() == 1);
}

TEST_CASE("ListaDeNodoCajonConFichaPrivadaNoPasa") {
  ListaDeNodo lista;
  CHECK(admitir(lista, directa(0, "192.168.1.20:7700")) == Admision::invalida);
  CHECK(admitir(lista, directa(1, "127.0.0.1:7700")) == Admision::invalida);
  CHECK(admitir(lista, directa(2, "100.64.0.1:7700")) == Admision::invalida);
  auto puerto_bajo = directa(3, "203.0.113.1:7700");
  puerto_bajo.publica.directo->puerto = 80;
  CHECK(admitir(lista, puerto_bajo) == Admision::invalida);
  CHECK(lista.fichas.empty());
}

TEST_CASE("ListaDeNodoRenovadaReemplazaSinContarDos") {
  ListaDeNodo lista;
  lista.topes.por_ip = 1;
  lista.topes.fichas = 1;
  CHECK(admitir(lista, directa(0, en("203.0.113.", 1))) == Admision::nueva);
  CHECK(admitir(lista, directa(0, en("203.0.113.", 1), kFecha + 60)) == Admision::renovada);
  CHECK(lista.fichas.size() == 1);
  CHECK(lista.fichas.begin()->second.ficha.fecha == kFecha + 60);
}

TEST_CASE("ListaDeNodoViejaNoReemplaza") {
  ListaDeNodo lista;
  CHECK(admitir(lista, directa(0, en("203.0.113.", 1), kFecha + 60)) == Admision::nueva);
  CHECK(admitir(lista, directa(0, en("203.0.113.", 1), kFecha)) == Admision::igual_o_vieja);
  CHECK(admitir(lista, directa(0, en("203.0.113.", 2), kFecha + 60)) == Admision::igual_o_vieja);
  CHECK(lista.fichas.begin()->second.ficha.fecha == kFecha + 60);
  CHECK(*lista.fichas.begin()->second.ficha.publica.directo == directorio_de_prueba::ip("203.0.113.1:7700"));
}

TEST_CASE("ListaDeNodoVencidaSale") {
  ListaDeNodo lista;
  const auto ficha = directa(0, en("203.0.113.", 1));
  CHECK(admitir(lista, ficha) == Admision::nueva);
  vencer_fichas(lista, kFecha + 9000);
  CHECK(lista.fichas.size() == 1);
  vencer_fichas(lista, kFecha + 9001);
  CHECK(lista.fichas.empty());
  CHECK(lista.cambio[ficha.publica.huella[0] >> 2]);
  CHECK(admitir(lista, ficha, "198.51.100.7:7700", kFecha + 9001) == Admision::invalida);
  CHECK(lista.fichas.empty());
}

TEST_CASE("ListaDeNodoFirmaCambiadaNoEntra") {
  ListaDeNodo lista;
  auto otra_fecha = directa(0, en("203.0.113.", 1));
  otra_fecha.fecha += 1;
  CHECK(admitir(lista, otra_fecha) == Admision::invalida);
  auto otra_ip = directa(1, en("203.0.113.", 2));
  otra_ip.publica.directo = directa(1, en("203.0.113.", 3)).publica.directo;
  CHECK(admitir(lista, otra_ip) == Admision::invalida);
  CHECK(lista.fichas.empty());
}

TEST_CASE("ListaDeNodoFichaQueFallaNoOcupaLugar") {
  ListaDeNodo lista;
  lista.topes.fichas = 1;
  lista.topes.por_ip = 1;
  const auto mala = directa(0, en("203.0.113.", 1, 7700));
  CHECK(admitir(lista, mala) == Admision::nueva);
  lista.fichas.at(mala.publica.huella).comprobacion = EstadoDeFicha::fallo;
  CHECK(admitir(lista, directa(1, en("203.0.113.", 1, 7701))) == Admision::nueva);
  CHECK(lista.fichas.size() == 2);
  CHECK(admitir(lista, mala) == Admision::igual_o_vieja);
  CHECK(estado_de(lista, mala) == EstadoDeFicha::fallo);
}

TEST_CASE("ListaDeNodoPendientesDeUnNodoConTopePropio") {
  ListaDeNodo lista;
  lista.topes.pendientes_por_red = 2;
  const auto primera = directa(0, en("203.0.113.", 1));
  CHECK(admitir(lista, primera) == Admision::nueva);
  CHECK(admitir(lista, directa(1, en("198.51.100.", 1))) == Admision::nueva);
  CHECK(admitir(lista, directa(2, en("192.0.2.", 1))) == Admision::tope_de_pendientes);
  CHECK(admitir(lista, directa(2, en("192.0.2.", 1)), "203.0.113.200:7700") == Admision::nueva);
  lista.fichas.at(primera.publica.huella).comprobacion = EstadoDeFicha::comprobada;
  CHECK(admitir(lista, directa(3, en("192.0.2.", 2))) == Admision::nueva);
  CHECK(lista.fichas.size() == 4);
}

TEST_CASE("ListaDeNodoRenovacionConLaMismaDireccionSigueComprobada") {
  ListaDeNodo lista;
  const auto ficha = directa(0, en("203.0.113.", 1));
  CHECK(admitir(lista, ficha) == Admision::nueva);
  CHECK(estado_de(lista, ficha) == EstadoDeFicha::sin_comprobar);
  lista.fichas.at(ficha.publica.huella).comprobacion = EstadoDeFicha::comprobada;
  lista.fichas.at(ficha.publica.huella).comprobada_en = al_rato();
  const auto misma = directa(0, en("203.0.113.", 1), kFecha + 600);
  CHECK(admitir(lista, misma, "198.51.100.7:7700", kFecha + 600, al_rato(std::chrono::minutes(10))) ==
        Admision::renovada);
  CHECK(estado_de(lista, ficha) == EstadoDeFicha::comprobada);
  CHECK(lista.fichas.at(ficha.publica.huella).comprobada_en == al_rato());
  const auto mudada = directa(0, en("203.0.113.", 2), kFecha + 1200);
  CHECK(admitir(lista, mudada, "198.51.100.7:7700", kFecha + 1200, al_rato(std::chrono::minutes(20))) ==
        Admision::renovada);
  CHECK(estado_de(lista, ficha) == EstadoDeFicha::sin_comprobar);
  lista.fichas.at(ficha.publica.huella).comprobacion = EstadoDeFicha::comprobada;
  lista.fichas.at(ficha.publica.huella).comprobada_en = al_rato(std::chrono::minutes(20));
  const auto tarde = directa(0, en("203.0.113.", 2), kFecha + 3600);
  CHECK(admitir(lista, tarde, "198.51.100.7:7700", kFecha + 3600, al_rato(std::chrono::minutes(51))) ==
        Admision::renovada);
  CHECK(estado_de(lista, ficha) == EstadoDeFicha::sin_comprobar);
}

TEST_CASE("ListaDeNodoQueFalloSeRenuevaConUnaMasNueva") {
  ListaDeNodo lista;
  const auto vieja = directa(0, en("203.0.113.", 1));
  CHECK(admitir(lista, vieja) == Admision::nueva);
  lista.fichas.at(vieja.publica.huella).comprobacion = EstadoDeFicha::fallo;
  CHECK(admitir(lista, vieja) == Admision::igual_o_vieja);
  CHECK(estado_de(lista, vieja) == EstadoDeFicha::fallo);
  const auto nueva = directa(0, en("203.0.113.", 1), kFecha + 60);
  CHECK(admitir(lista, nueva, "198.51.100.7:7700", kFecha + 60) == Admision::renovada);
  CHECK(estado_de(lista, nueva) == EstadoDeFicha::sin_comprobar);
}
