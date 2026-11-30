#include <cstddef>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

#include "directory/comprobaciones.h"
#include <doctest/doctest.h>

using namespace ventrik::directorio;

static_assert(std::is_constructible<Comprobaciones, const Huella&, const OpcionesDirectorio&>::value, "se arma con la huella y las opciones");

TEST_CASE("ComprobacionesCabTipos") {
  const Comprobada vacia;
  CHECK(vacia.huella == Huella{});
  CHECK_FALSE(vacia.bien);
  using Espera = decltype(std::declval<const Comprobaciones&>().espera_para(ventrik::red::Direccion{}, PorComprobar{}, Instante{}));
  CHECK(std::is_same<Espera, std::optional<Instante>>::value);
  using Empezar = decltype(std::declval<Comprobaciones&>().empezar(ventrik::red::Direccion{}, PorComprobar{}, Instante{}));
  CHECK(std::is_same<Empezar, bool>::value);
  using Avanzar = decltype(std::declval<Comprobaciones&>().avanzar(std::declval<const ventrik::relay::Listos&>(), Instante{}));
  CHECK(std::is_same<Avanzar, std::vector<Comprobada>>::value);
  using Plazo = decltype(std::declval<const Comprobaciones&>().proximo_plazo());
  CHECK(std::is_same<Plazo, std::optional<Instante>>::value);
  using Cuantas = decltype(std::declval<const Comprobaciones&>().cuantas());
  CHECK(std::is_same<Cuantas, std::size_t>::value);
}
