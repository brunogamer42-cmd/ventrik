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
static_assert(std::is_same<decltype(oficial_prendido(std::declval<const Guardados&>())), bool>::value, "");
static_assert(std::is_same<decltype(directorios_activos(std::declval<const Guardados&>(),
                                                        std::declval<const std::optional<ventrik::protocolo::RelayConocido>&>())),
                           std::vector<ventrik::protocolo::RelayConocido>>::value,
              "");
static_assert(std::is_same<decltype(destino_de_prueba(std::declval<const std::vector<ventrik::protocolo::RelayConocido>&>(),
                                                      std::declval<const Guardados&>(),
                                                      std::declval<const std::optional<ventrik::protocolo::RelayConocido>&>())),
                           DestinoDePrueba>::value,
              "");

TEST_CASE("ListaDeDirectoriosCabeceraDeclara") {
  const DestinoDePrueba vacio{};
  CHECK_FALSE(vacio.destino.has_value());
  CHECK_FALSE(vacio.por_directorio);
  const Guardados guardados{};
  CHECK(oficial_prendido(guardados));
  CHECK(directorios_activos(guardados, std::nullopt).empty());
  CHECK_FALSE(destino_de_prueba({}, guardados, std::nullopt).destino.has_value());
}
