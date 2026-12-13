#include <ostream>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <doctest/doctest.h>

#include "client/cierre.h"
#include "client/registro_del_programa.h"

using ventrik::cliente::armar_marca;
using ventrik::cliente::ComoSeCerro;
using ventrik::cliente::EventoAnotado;
using ventrik::cliente::EventoDelPrograma;
using ventrik::cliente::kBytesPorEvento;
using ventrik::cliente::kCabezaDeCierre;
using ventrik::cliente::leer_marca;
using ventrik::cliente::MarcaLeida;

namespace {
using Bytes = std::vector<std::uint8_t>;

EventoAnotado evento_de(std::uint64_t ms, EventoDelPrograma evento, std::uint32_t a, std::uint32_t b) {
  EventoAnotado anotado;
  anotado.ms = ms;
  anotado.evento = evento;
  anotado.a = a;
  anotado.b = b;
  return anotado;
}

MarcaLeida marca_de(ComoSeCerro como, std::uint32_t codigo, std::size_t eventos) {
  MarcaLeida marca;
  marca.como = como;
  marca.codigo = codigo;
  for (std::size_t i = 0; i < eventos; ++i) {
    marca.eventos.push_back(evento_de(1700000000000ull + i, EventoDelPrograma::reporte_guardado,
                                      static_cast<std::uint32_t>(i), 9));
  }
  return marca;
}

bool mismos(const std::vector<EventoAnotado>& x, const std::vector<EventoAnotado>& y) {
  if (x.size() != y.size()) {
    return false;
  }
  for (std::size_t i = 0; i < x.size(); ++i) {
    if (x[i].ms != y[i].ms || x[i].evento != y[i].evento || x[i].a != y[i].a || x[i].b != y[i].b) {
      return false;
    }
  }
  return true;
}
}

TEST_CASE("MarcaIdaYVuelta") {
  const MarcaLeida ida = marca_de(ComoSeCerro::por_error, 0xE06D7363u, 3);
  const Bytes bytes = armar_marca(ida);
  REQUIRE(bytes.size() == kCabezaDeCierre + 3 * kBytesPorEvento);
  const auto vuelta = leer_marca(bytes);
  REQUIRE(vuelta.has_value());
  CHECK(vuelta->como == ComoSeCerro::por_error);
  CHECK(vuelta->codigo == 0xE06D7363u);
  CHECK(mismos(vuelta->eventos, ida.eventos));
  CHECK(armar_marca(marca_de(ComoSeCerro::bien, 0, 201)).empty());
}

TEST_CASE("MarcaDanadaNoSeLee") {
  const Bytes buena = armar_marca(marca_de(ComoSeCerro::por_error, 7, 2));
  std::vector<Bytes> malas;
  malas.push_back(Bytes());
  malas.push_back(Bytes(50, 0xAB));
  malas.push_back(Bytes(buena.begin(), buena.begin() + 10));
  Bytes firma = buena;
  firma[0] = static_cast<std::uint8_t>(firma[0] ^ 0xFFu);
  malas.push_back(firma);
  Bytes formato = buena;
  formato[4] = 2;
  malas.push_back(formato);
  Bytes como0 = buena;
  como0[5] = 0;
  malas.push_back(como0);
  Bytes como4 = buena;
  como4[5] = 4;
  malas.push_back(como4);
  Bytes cantidad = buena;
  cantidad[10] = 3;
  malas.push_back(cantidad);
  Bytes cantidad_enorme = buena;
  cantidad_enorme[10] = 201;
  malas.push_back(cantidad_enorme);
  Bytes de_mas = buena;
  de_mas.push_back(0);
  malas.push_back(de_mas);
  Bytes corto = buena;
  corto.pop_back();
  malas.push_back(corto);
  malas.push_back(Bytes(4000, 0));
  for (const Bytes& mala : malas) {
    CHECK_FALSE(leer_marca(mala).has_value());
  }
}

TEST_CASE("MarcaConEventoMaloSeLeeVacia") {
  Bytes bytes = armar_marca(marca_de(ComoSeCerro::por_error, 77, 2));
  bytes[kCabezaDeCierre + 8] = 9;
  const auto leida = leer_marca(bytes);
  REQUIRE(leida.has_value());
  CHECK(leida->como == ComoSeCerro::por_error);
  CHECK(leida->codigo == 77);
  CHECK(leida->eventos.empty());
  Bytes segundo = armar_marca(marca_de(ComoSeCerro::sin_despedirse, 5, 2));
  segundo[kCabezaDeCierre + kBytesPorEvento + 8] = 0;
  const auto otra = leer_marca(segundo);
  REQUIRE(otra.has_value());
  CHECK(otra->eventos.empty());
}
