#include <cstddef>
#include <cstdint>
#include <iterator>

#include "common/plegado_tabla.h"
#include <doctest/doctest.h>

namespace {

constexpr bool ordenada_sin_repetir() {
  for (std::size_t i = 1; i < std::size(ventrik::kLetrasParecidas); ++i) {
    if (ventrik::kLetrasParecidas[i - 1].codigo >= ventrik::kLetrasParecidas[i].codigo) {
      return false;
    }
  }
  return true;
}

static_assert(ordenada_sin_repetir());
static_assert(std::size(ventrik::kLetrasParecidas) == 59);
static_assert(std::size(ventrik::kNumerosParecidos) == 10);
static_assert(ventrik::kNumerosParecidos[0] == 'O');
static_assert(ventrik::kNumerosParecidos[2] == '2');
static_assert(ventrik::kNumerosParecidos[7] == 'T');
static_assert(ventrik::kPrimeraLetraMatematica == 0x1D400);
static_assert(ventrik::kUltimaLetraMatematica == 0x1D6A3);
static_assert(ventrik::kPrimerNumeroMatematico == 0x1D7CE);
static_assert(ventrik::kUltimoNumeroMatematico == 0x1D7FF);

}

TEST_CASE("CabPlegadoTabla: la tabla de letras parecidas") {
  CHECK(ventrik::kLetrasParecidas[0].codigo == 0x0391);
  CHECK(ventrik::kLetrasParecidas[0].letra == 'A');
  CHECK(ventrik::kLetrasParecidas[std::size(ventrik::kLetrasParecidas) - 1].codigo == 0x2134);
  CHECK(ventrik::kLetrasParecidas[std::size(ventrik::kLetrasParecidas) - 1].letra == 'O');
}
