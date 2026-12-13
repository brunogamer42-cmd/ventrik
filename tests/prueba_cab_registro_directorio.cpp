#include <cstddef>
#include <type_traits>

#include "directory/registro_directorio.h"
#include <doctest/doctest.h>

using ventrik::directorio::EventoDirectorio;

static_assert(static_cast<std::size_t>(EventoDirectorio::cantidad) == 21, "veintiun eventos");
static_assert(std::is_enum<EventoDirectorio>::value, "enum");

TEST_CASE("DirectorioCabVeinteEventosEnOrden") {
  CHECK(static_cast<int>(EventoDirectorio::arranco) == 0);
  CHECK(static_cast<int>(EventoDirectorio::cerrando) == 19);
  CHECK(static_cast<int>(EventoDirectorio::cantidad) == 21);
}
