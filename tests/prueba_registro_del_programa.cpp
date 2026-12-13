#include <ostream>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <gsl/gsl>

#include <doctest/doctest.h>

#include "client/registro_del_programa.h"
#include "common/texto.h"
#include "common/textos.h"

using ventrik::Clave;
using ventrik::cliente::EventoAnotado;
using ventrik::cliente::EventoDelPrograma;
using ventrik::cliente::RegistroDelPrograma;
using ventrik::cliente::armar_eventos;
using ventrik::cliente::kBytesPorEvento;
using ventrik::cliente::kMaximoEventos;
using ventrik::cliente::leer_eventos;

namespace {
using Bytes = std::vector<std::uint8_t>;

EventoAnotado evento_de(std::uint64_t ms, EventoDelPrograma evento, std::uint32_t a = 0, std::uint32_t b = 0) {
  EventoAnotado anotado;
  anotado.ms = ms;
  anotado.evento = evento;
  anotado.a = a;
  anotado.b = b;
  return anotado;
}

bool igual(const EventoAnotado& x, const EventoAnotado& y) {
  return x.ms == y.ms && x.evento == y.evento && x.a == y.a && x.b == y.b;
}

}

TEST_CASE("AnilloDeDoscientos") {
  RegistroDelPrograma registro;
  CHECK(registro.copia().empty());
  for (std::uint32_t i = 0; i < 250; ++i) {
    registro.anotar(EventoDelPrograma::reporte_guardado, i, i + 1000);
  }
  const auto copia = registro.copia();
  REQUIRE(copia.size() == kMaximoEventos);
  CHECK(copia.front().a == 50);
  CHECK(copia.front().b == 1050);
  CHECK(copia.back().a == 249);
  CHECK(copia.front().evento == EventoDelPrograma::reporte_guardado);
  for (std::size_t i = 1; i < copia.size(); ++i) {
    CHECK(copia[i].a == copia[i - 1].a + 1);
    CHECK(copia[i].ms >= copia[i - 1].ms);
  }
  CHECK(copia.front().ms > 1600000000000ull);

  RegistroDelPrograma pocos;
  pocos.anotar(EventoDelPrograma::arranco);
  pocos.anotar(EventoDelPrograma::reporte_enviado);
  const auto dos = pocos.copia();
  REQUIRE(dos.size() == 2);
  CHECK(dos[0].evento == EventoDelPrograma::arranco);
  CHECK(dos[1].evento == EventoDelPrograma::reporte_enviado);
}

TEST_CASE("ArmarYLeerEventos") {
  const std::vector<EventoAnotado> eventos = {
      evento_de(0x0102030405060708ull, EventoDelPrograma::cierre_anterior, 0x11223344u, 0x55667788u),
      evento_de(1700000000000ull, EventoDelPrograma::reporte_negado, 2, 60),
      evento_de(5, EventoDelPrograma::arranco)};
  const Bytes bytes = armar_eventos(eventos);
  REQUIRE(bytes.size() == 3 * kBytesPorEvento);
  CHECK(bytes[0] == 0x08);
  CHECK(bytes[7] == 0x01);
  CHECK(bytes[8] == 2);
  CHECK(bytes[9] == 0x44);
  CHECK(bytes[12] == 0x11);
  CHECK(bytes[13] == 0x88);
  CHECK(bytes[16] == 0x55);
  const auto leidos = leer_eventos(bytes, 3);
  REQUIRE(leidos.has_value());
  REQUIRE(leidos->size() == 3);
  for (std::size_t i = 0; i < 3; ++i) {
    CHECK(igual((*leidos)[i], eventos[i]));
  }
  CHECK(armar_eventos({}).empty());
  const auto vacios = leer_eventos(Bytes{}, 0);
  REQUIRE(vacios.has_value());
  CHECK(vacios->empty());
  CHECK(armar_eventos(std::vector<EventoAnotado>(kMaximoEventos + 1)).empty());
}

TEST_CASE("EventoFueraDeRangoNoSeLee") {
  for (const std::uint8_t malo : std::vector<std::uint8_t>{0, 7, 100, 255}) {
    Bytes bytes = armar_eventos({evento_de(1, EventoDelPrograma::arranco)});
    REQUIRE(bytes.size() == kBytesPorEvento);
    bytes[8] = malo;
    CHECK_FALSE(leer_eventos(bytes, 1).has_value());
  }
  Bytes dos = armar_eventos({evento_de(1, EventoDelPrograma::arranco), evento_de(2, EventoDelPrograma::arranco)});
  dos[kBytesPorEvento + 8] = 9;
  CHECK_FALSE(leer_eventos(dos, 2).has_value());
}

TEST_CASE("LargoQueNoCierraNoSeLee") {
  const Bytes tres = armar_eventos({evento_de(1, EventoDelPrograma::arranco), evento_de(2, EventoDelPrograma::arranco),
                                    evento_de(3, EventoDelPrograma::arranco)});
  REQUIRE(tres.size() == 51);
  CHECK(leer_eventos(tres, 3).has_value());
  CHECK_FALSE(leer_eventos(tres, 2).has_value());
  CHECK_FALSE(leer_eventos(tres, 4).has_value());
  CHECK_FALSE(leer_eventos(tres, 0).has_value());
  const Bytes corto(tres.begin(), tres.end() - 1);
  CHECK_FALSE(leer_eventos(corto, 3).has_value());
  const Bytes largo(tres.size() + 1, 0);
  CHECK_FALSE(leer_eventos(largo, 3).has_value());
  Bytes exceso((kMaximoEventos + 1) * kBytesPorEvento, 0);
  for (std::size_t i = 0; i <= kMaximoEventos; ++i) {
    exceso[i * kBytesPorEvento + 8] = 1;
  }
  CHECK_FALSE(leer_eventos(exceso, kMaximoEventos + 1).has_value());
  CHECK(leer_eventos(Bytes(exceso.begin(), exceso.end() - static_cast<std::ptrdiff_t>(kBytesPorEvento)), kMaximoEventos)
            .has_value());
}

TEST_CASE("VolcarCortaSinPedirMemoria") {
  RegistroDelPrograma registro;
  std::array<std::uint8_t, 100> nada{};
  CHECK(registro.volcar(gsl::span<std::uint8_t>(nada.data(), nada.size())) == 0);
  for (std::uint32_t i = 0; i < 5; ++i) {
    registro.anotar(EventoDelPrograma::reporte_guardado, i, 7);
  }
  std::array<std::uint8_t, 3 * kBytesPorEvento + 5> corto{};
  const std::size_t escritos = registro.volcar(gsl::span<std::uint8_t>(corto.data(), corto.size()));
  CHECK(escritos == 3 * kBytesPorEvento);
  const auto leidos = leer_eventos(gsl::span<const std::uint8_t>(corto.data(), escritos), 3);
  REQUIRE(leidos.has_value());
  CHECK((*leidos)[0].a == 0);
  CHECK((*leidos)[2].a == 2);
  CHECK((*leidos)[1].b == 7);
  std::array<std::uint8_t, 16> chico{};
  CHECK(registro.volcar(gsl::span<std::uint8_t>(chico.data(), chico.size())) == 0);
  CHECK(registro.volcar(gsl::span<std::uint8_t>()) == 0);

  for (std::uint32_t i = 5; i < 260; ++i) {
    registro.anotar(EventoDelPrograma::arranco, i);
  }
  std::array<std::uint8_t, kMaximoEventos * kBytesPorEvento + 50> grande{};
  const std::size_t todo = registro.volcar(gsl::span<std::uint8_t>(grande.data(), grande.size()));
  CHECK(todo == kMaximoEventos * kBytesPorEvento);
  const Bytes esperado = armar_eventos(registro.copia());
  REQUIRE(esperado.size() == todo);
  CHECK(Bytes(grande.begin(), grande.begin() + static_cast<std::ptrdiff_t>(todo)) == esperado);
}
