#include <functional>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>

#include "client/ui/ajustes_directorios.h"
#include <doctest/doctest.h>

using namespace ventrik::ui;

static_assert(std::is_same<decltype(EstadoDeDirectorios::enlace), Campo>::value, "");
static_assert(std::is_same<decltype(EstadoDeDirectorios::por_confirmar), std::optional<ventrik::protocolo::RelayConocido>>::value,
              "");
static_assert(std::is_same<decltype(EstadoDeDirectorios::error), std::string>::value, "");
static_assert(std::is_same<decltype(EstadoDeDirectorios::oficial), std::optional<ventrik::protocolo::RelayConocido>>::value,
              "");
static_assert(std::is_same<decltype(EstadoDeDirectorios::oficial_leido), bool>::value, "");
static_assert(std::is_same<decltype(reiniciar_directorios(std::declval<EstadoDeDirectorios&>())), void>::value, "");
static_assert(std::is_same<decltype(dibujar_directorios_de_ajustes(
                               std::declval<ventrik::Idioma>(), std::declval<EstadoDeDirectorios&>(),
                               std::declval<const ventrik::cliente::Guardados&>(),
                               std::declval<const std::function<ventrik::cliente::Guardados&()>&>(), 0.0f, 0.0f, 0.0f)),
                           float>::value,
              "");

TEST_CASE("AjustesDirectoriosCabeceraDeclara") {
  const EstadoDeDirectorios estado;
  CHECK_FALSE(estado.por_confirmar.has_value());
  CHECK_FALSE(estado.oficial.has_value());
  CHECK_FALSE(estado.oficial_leido);
  CHECK(estado.error.empty());
  CHECK(estado.enlace[0] == '\0');
}
