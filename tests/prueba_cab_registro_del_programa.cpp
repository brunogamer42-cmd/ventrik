#include <ostream>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include <gsl/gsl>

#include <doctest/doctest.h>

#include "client/registro_del_programa.h"

using ventrik::cliente::EventoAnotado;
using ventrik::cliente::EventoDelPrograma;
using ventrik::cliente::RegistroDelPrograma;

static_assert(ventrik::cliente::kMaximoEventos == 200);
static_assert(ventrik::cliente::kBytesPorEvento == 17);
static_assert(std::is_same_v<std::underlying_type_t<EventoDelPrograma>, std::uint8_t>);
static_assert(static_cast<int>(EventoDelPrograma::arranco) == 1);
static_assert(static_cast<int>(EventoDelPrograma::cierre_anterior) == 2);
static_assert(static_cast<int>(EventoDelPrograma::reporte_guardado) == 3);
static_assert(static_cast<int>(EventoDelPrograma::reporte_enviado) == 4);
static_assert(static_cast<int>(EventoDelPrograma::reporte_sin_buzon) == 5);
static_assert(static_cast<int>(EventoDelPrograma::reporte_negado) == 6);
static_assert(std::is_same_v<decltype(EventoAnotado::ms), std::uint64_t>);
static_assert(std::is_same_v<decltype(EventoAnotado::evento), EventoDelPrograma>);
static_assert(std::is_same_v<decltype(EventoAnotado::a), std::uint32_t>);
static_assert(std::is_same_v<decltype(EventoAnotado::b), std::uint32_t>);
static_assert(!std::is_copy_constructible_v<RegistroDelPrograma>);
static_assert(std::is_default_constructible_v<RegistroDelPrograma>);
static_assert(std::is_same_v<decltype(&RegistroDelPrograma::copia),
                             std::vector<EventoAnotado> (RegistroDelPrograma::*)() const>);
static_assert(std::is_same_v<decltype(&RegistroDelPrograma::volcar),
                             std::size_t (RegistroDelPrograma::*)(gsl::span<std::uint8_t>) const noexcept>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::registro_del_programa), RegistroDelPrograma& (*)()>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::linea_de_evento),
                             std::string (*)(const EventoAnotado&, ventrik::Idioma)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::leer_eventos),
                             std::optional<std::vector<EventoAnotado>> (*)(gsl::span<const std::uint8_t>, std::size_t)>);

TEST_CASE("CabeceraRegistroDelPrograma") {
  const EventoAnotado vacio;
  CHECK(vacio.ms == 0);
  CHECK(vacio.evento == EventoDelPrograma::arranco);
  CHECK(vacio.a == 0);
  CHECK(vacio.b == 0);
  CHECK(ventrik::cliente::kMaximoEventos * ventrik::cliente::kBytesPorEvento == 3400);
}
