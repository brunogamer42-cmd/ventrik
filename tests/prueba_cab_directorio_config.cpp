#include <string>
#include <type_traits>
#include <vector>

#include "common/protocol/directorio_config.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;

static_assert(std::is_same_v<decltype(ConfigDeLista::directorios), std::vector<RelayConocido>>);
static_assert(std::is_same_v<decltype(ConfigDeLista::categoria), Categoria>);
static_assert(std::is_same_v<decltype(ConfigDeLista::etiquetas), std::vector<std::string>>);

TEST_CASE("DirectorioCabConfigValoresDeFabrica") {
  const ConfigDeLista config;
  CHECK_FALSE(config.aparecer);
  CHECK(config.oficial);
  CHECK_FALSE(config.oficial_local);
  CHECK(config.directorios.empty());
  CHECK(config.descripcion.empty());
  CHECK(config.categoria == Categoria::charla);
  CHECK(config.etiquetas.empty());
  CHECK(config.pais.empty());
  CHECK(config.ciudad.empty());
  CHECK(config.reglas.empty());
}
