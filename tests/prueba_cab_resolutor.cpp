#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "directory/resolutor.h"
#include <doctest/doctest.h>

using namespace ventrik::directorio;

static_assert(kMaximoNombresEnCola == 64, "cola");
static_assert(kMaximoNombresGuardados == 256, "guardados");
static_assert(kDuraUnNombre == std::chrono::minutes(10), "dura un nombre");
static_assert(kDuraUnNombreFallido == std::chrono::minutes(1), "dura un nombre fallido");
static_assert(!std::is_copy_constructible<Resolutor>::value, "sin copia");
static_assert(!std::is_copy_assignable<Resolutor>::value, "sin asignacion");
static_assert(std::is_constructible<Resolutor, Resolver>::value, "se arma con un resolver");
static_assert(!std::is_convertible<Resolver, Resolutor>::value, "constructor explicito");

TEST_CASE("ResolutorCabTipos") {
  CHECK(std::is_same<Resolver, std::function<std::vector<ventrik::red::Direccion>(std::string_view, std::uint16_t)>>::value);
  using Buscar = decltype(std::declval<Resolutor&>().buscar(std::string{}, std::uint16_t{}, ventrik::red::ClaveDeIp{}, Instante{}));
  CHECK(std::is_same<Buscar, std::optional<std::vector<ventrik::red::Direccion>>>::value);
  CHECK(std::is_same<decltype(std::declval<Resolutor&>().fijar(std::string{}, std::uint16_t{})), void>::value);
}
