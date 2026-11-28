#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <type_traits>

#include <doctest/doctest.h>

#include "directory/base_directorio.h"

using ventrik::directorio::BaseDirectorio;

static_assert(ventrik::directorio::kVersionBaseDirectorio == 1);
static_assert(ventrik::directorio::kMaximoReportes == 10000);
static_assert(ventrik::directorio::kMaximoBytesDeReportes == 52428800);
static_assert(ventrik::directorio::kMaximoBytesDeReportes == 50ull * 1024 * 1024);
static_assert(ventrik::directorio::kMaximoNombresConocidos == 10000);
static_assert(ventrik::directorio::kMsNombreConocido == 2592000000ull);
static_assert(ventrik::directorio::kMsNombreConocido == 30ull * 24 * 60 * 60 * 1000);
static_assert(std::is_same_v<decltype(ventrik::directorio::kMaximoReportes), const std::size_t>);
static_assert(std::is_same_v<decltype(ventrik::directorio::kMaximoNombresConocidos), const std::size_t>);
static_assert(std::is_same_v<decltype(ventrik::directorio::kMaximoBytesDeReportes), const std::uint64_t>);
static_assert(std::is_same_v<decltype(ventrik::directorio::kMsNombreConocido), const std::uint64_t>);
static_assert(std::is_same_v<decltype(&BaseDirectorio::abrir), std::unique_ptr<BaseDirectorio> (*)(const std::wstring&)>);
static_assert(std::is_same_v<decltype(&BaseDirectorio::version), int (BaseDirectorio::*)()>);
static_assert(!std::is_copy_constructible_v<BaseDirectorio>);
static_assert(!std::is_copy_assignable_v<BaseDirectorio>);
static_assert(!std::is_default_constructible_v<BaseDirectorio>);

TEST_CASE("BaseDirectorioConstantes") {
  CHECK(ventrik::directorio::kVersionBaseDirectorio == 1);
  CHECK(ventrik::directorio::kMaximoReportes == 10000);
  CHECK(ventrik::directorio::kMaximoNombresConocidos == 10000);
  CHECK(ventrik::directorio::kMaximoBytesDeReportes == 52428800);
  CHECK(ventrik::directorio::kMsNombreConocido == 2592000000ull);
}
