#include <cstdint>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

#include "client/lista_de_directorios.h"
#include <doctest/doctest.h>

using namespace ventrik::cliente;

static_assert(static_cast<int>(AgregarDirectorio::agregado) == 0, "");
static_assert(static_cast<int>(AgregarDirectorio::repetido) == 1, "");
static_assert(static_cast<int>(AgregarDirectorio::lleno) == 2, "");
static_assert(std::is_same<decltype(DestinoDePrueba::destino), std::optional<ventrik::protocolo::RelayConocido>>::value,
              "");
static_assert(std::is_same<decltype(DestinoDePrueba::por_directorio), bool>::value, "");
static_assert(std::is_same<decltype(agregar_directorio(std::declval<Guardados&>(),
                                                       std::declval<const ventrik::protocolo::RelayConocido&>())),
                           AgregarDirectorio>::value,
              "");
static_assert(std::is_same<decltype(quitar_directorio(std::declval<Guardados&>(),
                                                      std::declval<const ventrik::cifrado::Huella::Bytes&>())),
                           bool>::value,
              "");
static_assert(std::is_same<decltype(destino_de_prueba(std::declval<const std::vector<ventrik::protocolo::RelayConocido>&>(),
                                                      std::declval<const Guardados&>())),
                           DestinoDePrueba>::value,
              "");

TEST_CASE("ListaDeDirectoriosCabeceraDeclara") {
  const DestinoDePrueba vacio{};
  CHECK_FALSE(vacio.destino.has_value());
  CHECK_FALSE(vacio.por_directorio);
  const Guardados guardados{};
  CHECK_FALSE(destino_de_prueba({}, guardados).destino.has_value());
}
