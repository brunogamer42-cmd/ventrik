#include <string>
#include <type_traits>

#include "directory/arranque_directorio.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;

TEST_CASE("ArranqueDirectorioCabTipos") {
  static_assert(std::is_same<decltype(&arrancar), int (*)(Directorio&, const OpcionesDirectorio&, const std::wstring&,
                                                          HANDLE, Idioma, const servidor::Registro::Escribir&)>::value,
                "arrancar");
  CHECK(true);
}
