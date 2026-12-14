#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "common/cifrado/clave.h"
#include "common/protocol/lista_de_nodo.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::protocolo;

namespace {
constexpr std::uint64_t kFecha = 1800000000;

using HuellaDeFicha = cifrado::Huella::Bytes;

HuellaDeFicha huella(std::uint8_t primero, std::uint8_t segundo) {
  HuellaDeFicha bytes{};
  bytes[0] = primero;
  bytes[1] = segundo;
  return bytes;
}

FichaFirmada falsa(std::uint8_t primero, std::uint8_t segundo, std::uint64_t fecha = kFecha) {
  FichaFirmada ficha;
  ficha.publica.huella = huella(primero, segundo);
  ficha.fecha = fecha;
  return ficha;
}

void poner(ListaDeNodo& lista, const FichaFirmada& ficha, EstadoDeFicha estado = EstadoDeFicha::comprobada) {
  FichaDeNodo guardada;
  guardada.ficha = ficha;
  guardada.comprobacion = estado;
  lista.fichas[ficha.publica.huella] = guardada;
  lista.cambio[ficha.publica.huella[0] >> 2] = true;
}

std::uint64_t resumen_esperado(const std::vector<FichaFirmada>& fichas) {
  std::vector<std::uint8_t> bytes;
  for (const auto& ficha : fichas) {
    bytes.insert(bytes.end(), ficha.publica.huella.begin(), ficha.publica.huella.end());
    for (int i = 0; i < 8; ++i) bytes.push_back(static_cast<std::uint8_t>(ficha.fecha >> (8 * i)));
  }
  const auto resumen = cifrado::resumir(gsl::span<const std::uint8_t>(bytes.data(), bytes.size()));
  REQUIRE(resumen.has_value());
  std::uint64_t valor = 0;
  for (int i = 0; i < 8; ++i) valor |= static_cast<std::uint64_t>((*resumen)[static_cast<std::size_t>(i)]) << (8 * i);
  return valor;
}
}

TEST_CASE("CajonesDeNodoCajonEsElPrimerByteCorrido") {
  CHECK(cajon_de(huella(0x00, 9)) == 0);
  CHECK(cajon_de(huella(0x03, 9)) == 0);
  CHECK(cajon_de(huella(0x04, 0)) == 1);
  CHECK(cajon_de(huella(0x80, 0)) == 32);
  CHECK(cajon_de(huella(0xFF, 0)) == 63);
}

TEST_CASE("CajonesDeNodoMismasFichasMismoResumen") {
  ListaDeNodo a;
  ListaDeNodo b;
  poner(a, falsa(0x10, 1));
  poner(a, falsa(0x10, 2));
  poner(a, falsa(0x80, 1));
  poner(b, falsa(0x80, 1));
  poner(b, falsa(0x10, 2));
  poner(b, falsa(0x10, 1));
  const ResumenesDeNodo de_a = resumenes(a, kFecha);
  const ResumenesDeNodo de_b = resumenes(b, kFecha);
  CHECK(de_a == de_b);
  CHECK(cajones_distintos(de_a, de_b) == 0);
  CHECK(de_a[0] == 0);
  CHECK(de_a[4] == resumen_esperado({falsa(0x10, 1), falsa(0x10, 2)}));
  CHECK(de_a[32] == resumen_esperado({falsa(0x80, 1)}));
  CHECK_FALSE(a.cambio[4]);
  CHECK(a.resumen == de_a);
}

TEST_CASE("CajonesDeNodoDistintasDanMascara") {
  ListaDeNodo a;
  ListaDeNodo b;
  poner(a, falsa(0x10, 1));
  poner(b, falsa(0x10, 1));
  poner(b, falsa(0xFC, 1));
  CHECK(cajones_distintos(resumenes(a, kFecha), resumenes(b, kFecha)) == (std::uint64_t{1} << 63));
  poner(a, falsa(0x10, 1, kFecha + 60));
  const std::uint64_t esperada = (std::uint64_t{1} << 63) | (std::uint64_t{1} << 4);
  CHECK(cajones_distintos(resumenes(a, kFecha), resumenes(b, kFecha)) == esperada);
  ResumenesDeNodo mios{};
  ResumenesDeNodo suyos{};
  suyos[5] = 7;
  suyos[0] = 1;
  CHECK(cajones_distintos(mios, suyos) == ((std::uint64_t{1} << 5) | 1));
}

TEST_CASE("CajonesDeNodoIndiceOrdenadoPorHuella") {
  ListaDeNodo lista;
  poner(lista, falsa(0x30, 9));
  poner(lista, falsa(0x31, 1, kFecha + 5));
  poner(lista, falsa(0x30, 2));
  poner(lista, falsa(0x34, 0));
  const auto indice = indice_de_cajon(lista, 12);
  REQUIRE(indice.size() == 3);
  CHECK(indice[0].huella == huella(0x30, 2));
  CHECK(indice[1].huella == huella(0x30, 9));
  CHECK(indice[2].huella == huella(0x31, 1));
  CHECK(indice[2].fecha == kFecha + 5);
  CHECK(indice_de_cajon(lista, 64).empty());
  CHECK(indice_de_cajon(lista, 0).empty());
}

TEST_CASE("CajonesDeNodoQueMeFaltaPideSoloLoNuevo") {
  ListaDeNodo lista;
  poner(lista, falsa(0x40, 1));
  poner(lista, falsa(0x40, 2, kFecha - 60));
  poner(lista, falsa(0x40, 4, kFecha + 60));
  poner(lista, falsa(0x40, 5), EstadoDeFicha::sin_comprobar);
  poner(lista, falsa(0x40, 6), EstadoDeFicha::fallo);
  const std::vector<HuellaYFecha> del_otro = {{huella(0x40, 1), kFecha}, {huella(0x40, 2), kFecha},
                                              {huella(0x40, 3), kFecha}, {huella(0x40, 4), kFecha},
                                              {huella(0x40, 5), kFecha}, {huella(0x40, 6), kFecha}};
  const std::vector<HuellaDeFicha> pedir = {huella(0x40, 2), huella(0x40, 3)};
  CHECK(que_me_falta(lista, del_otro) == pedir);
  CHECK(que_me_falta(ListaDeNodo{}, del_otro).size() == 6);
}

TEST_CASE("CajonesDeNodoSoloSeMandaLoPedido") {
  ListaDeNodo lista;
  poner(lista, falsa(0x50, 1));
  poner(lista, falsa(0x50, 2), EstadoDeFicha::sin_comprobar);
  poner(lista, falsa(0x50, 3), EstadoDeFicha::fallo);
  poner(lista, falsa(0x50, 4));
  const auto mandadas = fichas_pedidas(lista, {huella(0x50, 2), huella(0x50, 3), huella(0x50, 9), huella(0x50, 1)});
  REQUIRE(mandadas.size() == 1);
  CHECK(mandadas[0].publica.huella == huella(0x50, 1));
  CHECK(fichas_pedidas(lista, {}).empty());
}

TEST_CASE("CajonesDeNodoFichaQueFallaNoSePasaPorCajon") {
  ListaDeNodo lista;
  poner(lista, falsa(0x20, 1), EstadoDeFicha::fallo);
  poner(lista, falsa(0x20, 2));
  const auto indice = indice_de_cajon(lista, 8);
  REQUIRE(indice.size() == 1);
  CHECK(indice[0].huella == huella(0x20, 2));
  CHECK(resumenes(lista, kFecha)[8] == resumen_esperado({falsa(0x20, 2)}));
  CHECK(fichas_pedidas(lista, {huella(0x20, 1)}).empty());
}

TEST_CASE("CajonesDeNodoSinComprobarNoSePasa") {
  ListaDeNodo lista;
  poner(lista, falsa(0x24, 1), EstadoDeFicha::sin_comprobar);
  CHECK(indice_de_cajon(lista, 9).empty());
  CHECK(resumenes(lista, kFecha)[9] == 0);
  CHECK(fichas_pedidas(lista, {huella(0x24, 1)}).empty());
}

TEST_CASE("CajonesDeNodoVencidaNoEntraEnElResumen") {
  ListaDeNodo lista;
  poner(lista, falsa(0x44, 1));
  CHECK(resumenes(lista, kFecha)[17] != 0);
  CHECK(resumenes(lista, kFecha + 9001)[17] == 0);
  CHECK(lista.fichas.empty());
}
