#include <algorithm>
#include <chrono>
#include <cstdint>

#include <gsl/gsl>

#include "server/voz.h"
#include <doctest/doctest.h>

TEST_CASE("Filtro69S05 voz del servidor: si renovar la clave falla, la persona conserva su numero hasta la baja") {
  ventrik::servidor::Voz voz({}, [](const ventrik::red::Direccion&, gsl::span<const std::uint8_t>) {});
  REQUIRE(voz.ok());
  const auto ahora = std::chrono::steady_clock::now();
  const ventrik::servidor::Derivar bien = [](gsl::span<const std::uint8_t>, gsl::span<std::uint8_t> salida) {
    std::fill(salida.begin(), salida.end(), std::uint8_t{7});
    return true;
  };
  const ventrik::servidor::Derivar mal = [](gsl::span<const std::uint8_t>, gsl::span<std::uint8_t>) { return false; };
  REQUIRE(voz.alta(1, 1, ahora, bien));
  const std::uint64_t numero = voz.numero_de(1);
  REQUIRE(numero != 0);
  CHECK_FALSE(voz.renovar(1, ahora, mal));
  CHECK(voz.numero_de(1) == numero);
  voz.baja(1);
  CHECK(voz.numero_de(1) == 0);
}
