#include <chrono>
#include <cstddef>
#include <cstdint>

#include "lista_de_nodo_de_prueba.h"
#include "common/protocol/lista_de_nodo.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;
using namespace lista_de_nodo_de_prueba;

namespace {
struct Contador {
  std::size_t llamadas = 0;
  bool aprueba = true;
};

ComprobadorDeNodo que_cuenta(Contador& contador) {
  return [&contador](const FichaFirmada&) {
    ++contador.llamadas;
    return contador.aprueba;
  };
}

std::size_t con_estado(const ListaDeNodo& lista, EstadoDeFicha estado) {
  std::size_t cuenta = 0;
  for (const auto& guardada : lista.fichas) {
    if (guardada.second.comprobacion == estado) ++cuenta;
  }
  return cuenta;
}
}

TEST_CASE("ComprobarListaDeNodoComprobacionPorCajonUnaVezCada30MinPorIp") {
  ListaDeNodo lista;
  CHECK(admitir(lista, directa(0, en("203.0.113.", 10, 7700))) == Admision::nueva);
  CHECK(admitir(lista, directa(1, en("203.0.113.", 10, 7701))) == Admision::nueva);
  Contador contador;
  CHECK(comprobar_fichas(lista, que_cuenta(contador), al_rato()) == 1);
  CHECK(contador.llamadas == 1);
  CHECK(con_estado(lista, EstadoDeFicha::comprobada) == 1);
  CHECK(comprobar_fichas(lista, que_cuenta(contador), al_rato(std::chrono::minutes(29))) == 0);
  CHECK(comprobar_fichas(lista, que_cuenta(contador), al_rato(std::chrono::minutes(31))) == 1);
  CHECK(contador.llamadas == 2);
  CHECK(con_estado(lista, EstadoDeFicha::comprobada) == 2);
  CHECK(comprobar_fichas(lista, que_cuenta(contador), al_rato(std::chrono::minutes(70))) == 0);
  CHECK(contador.llamadas == 2);
}

TEST_CASE("ComprobarListaDeNodoComprobacionesConTopeTotalYPorRed") {
  ListaDeNodo por_red;
  por_red.topes.por_red = 20;
  for (int i = 0; i < 10; ++i) {
    CHECK(admitir(por_red, directa(static_cast<std::size_t>(i), en("203.0.113.", 1 + i))) == Admision::nueva);
  }
  Contador contador;
  CHECK(comprobar_fichas(por_red, que_cuenta(contador), al_rato()) == 8);
  CHECK(comprobar_fichas(por_red, que_cuenta(contador), al_rato(std::chrono::minutes(1))) == 0);
  CHECK(comprobar_fichas(por_red, que_cuenta(contador), al_rato(std::chrono::minutes(31))) == 2);
  CHECK(contador.llamadas == 10);

  ListaDeNodo total;
  total.topes.comprobaciones_por_minuto = 3;
  for (int i = 0; i < 4; ++i) {
    CHECK(admitir(total, directa(static_cast<std::size_t>(i), en("198.51.100.", 1 + i))) == Admision::nueva);
  }
  CHECK(comprobar_fichas(total, que_cuenta(contador), al_rato()) == 3);
  CHECK(comprobar_fichas(total, que_cuenta(contador), al_rato(std::chrono::seconds(30))) == 0);
  CHECK(comprobar_fichas(total, que_cuenta(contador), al_rato(std::chrono::seconds(61))) == 1);
  CHECK(con_estado(total, EstadoDeFicha::comprobada) == 4);
}

TEST_CASE("ComprobarListaDeNodoFallosRecordadosConTope") {
  ListaDeNodo lista;
  lista.topes.fallos_recordados = 2;
  Contador contador;
  contador.aprueba = false;
  const auto primera = directa(0, en("203.0.113.", 1));
  for (int i = 0; i < 3; ++i) {
    CHECK(admitir(lista, directa(static_cast<std::size_t>(i), en("203.0.113.", 1 + i))) == Admision::nueva);
    CHECK(comprobar_fichas(lista, que_cuenta(contador), al_rato(std::chrono::seconds(i))) == 1);
  }
  CHECK(lista.fichas.size() == 2);
  CHECK(con_estado(lista, EstadoDeFicha::fallo) == 2);
  CHECK(lista.fichas.count(primera.publica.huella) == 0);
}

TEST_CASE("ComprobarListaDeNodoFallaNoSeVuelveAComprobar") {
  ListaDeNodo lista;
  const auto ficha = directa(0, en("203.0.113.", 1));
  CHECK(admitir(lista, ficha) == Admision::nueva);
  Contador contador;
  contador.aprueba = false;
  CHECK(comprobar_fichas(lista, que_cuenta(contador), al_rato()) == 1);
  CHECK(con_estado(lista, EstadoDeFicha::fallo) == 1);
  CHECK(lista.cambio[ficha.publica.huella[0] >> 2]);
  CHECK(comprobar_fichas(lista, que_cuenta(contador), al_rato(std::chrono::minutes(31))) == 0);
  CHECK(contador.llamadas == 1);
  const auto renovada = directa(0, en("203.0.113.", 1), kFecha + 600);
  CHECK(admitir(lista, renovada, "198.51.100.7:7700", kFecha + 600, al_rato(std::chrono::minutes(40))) ==
        Admision::renovada);
  CHECK(con_estado(lista, EstadoDeFicha::sin_comprobar) == 1);
  contador.aprueba = true;
  CHECK(comprobar_fichas(lista, que_cuenta(contador), al_rato(std::chrono::minutes(62))) == 1);
  CHECK(con_estado(lista, EstadoDeFicha::comprobada) == 1);
  CHECK(lista.fichas.at(ficha.publica.huella).comprobada_en == al_rato(std::chrono::minutes(62)));
}

TEST_CASE("ComprobarListaDeNodoSinComprobadorNoHaceNada") {
  ListaDeNodo lista;
  CHECK(admitir(lista, directa(0, en("203.0.113.", 1))) == Admision::nueva);
  CHECK(comprobar_fichas(lista, ComprobadorDeNodo{}, al_rato()) == 0);
  CHECK(con_estado(lista, EstadoDeFicha::sin_comprobar) == 1);
  CHECK(lista.comprobaciones.empty());
}
