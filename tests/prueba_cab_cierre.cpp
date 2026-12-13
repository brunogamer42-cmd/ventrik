#include <ostream>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include <windows.h>

#include <gsl/gsl>

#include <doctest/doctest.h>

#include "client/cierre.h"

using ventrik::cliente::ComoSeCerro;
using ventrik::cliente::MarcaDeCierre;
using ventrik::cliente::MarcaLeida;

static_assert(std::is_same_v<std::underlying_type_t<ComoSeCerro>, std::uint8_t>);
static_assert(static_cast<int>(ComoSeCerro::bien) == 1);
static_assert(static_cast<int>(ComoSeCerro::sin_despedirse) == 2);
static_assert(static_cast<int>(ComoSeCerro::por_error) == 3);
static_assert(ventrik::cliente::kFirmaDeCierre == 0x43524B56u);
static_assert(ventrik::cliente::kFormatoDeCierre == 1);
static_assert(ventrik::cliente::kCabezaDeCierre == 11);
static_assert(ventrik::cliente::kMaximoArchivoDeCierre == 3411);
static_assert(std::is_same_v<decltype(MarcaLeida::codigo), std::uint32_t>);
static_assert(std::is_same_v<decltype(MarcaLeida::eventos), std::vector<ventrik::cliente::EventoAnotado>>);
static_assert(!std::is_copy_constructible_v<MarcaDeCierre>);
static_assert(!std::is_copy_assignable_v<MarcaDeCierre>);
static_assert(std::is_constructible_v<MarcaDeCierre, const std::wstring&>);
static_assert(!std::is_default_constructible_v<MarcaDeCierre>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::armar_marca),
                             std::vector<std::uint8_t> (*)(const MarcaLeida&)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::leer_marca),
                             std::optional<MarcaLeida> (*)(gsl::span<const std::uint8_t>)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::escribir_por_error), void (*)(std::uint32_t) noexcept>);
static_assert(std::is_same_v<decltype(&MarcaDeCierre::cerrar_bien), void (MarcaDeCierre::*)()>);
static_assert(std::is_same_v<decltype(&MarcaDeCierre::anterior),
                             const std::optional<MarcaLeida>& (MarcaDeCierre::*)() const>);

TEST_CASE("CabeceraCierre") {
  const MarcaLeida vacia;
  CHECK(vacia.como == ComoSeCerro::bien);
  CHECK(vacia.codigo == 0);
  CHECK(vacia.eventos.empty());
  CHECK(std::wstring(ventrik::cliente::kArchivoDeCierre) == L"\\cierre.dat");
  CHECK(ventrik::cliente::kMaximoArchivoDeCierre ==
        ventrik::cliente::kCabezaDeCierre + ventrik::cliente::kMaximoEventos * ventrik::cliente::kBytesPorEvento);
}
