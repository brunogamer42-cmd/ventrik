#include <cstdint>
#include <optional>

#include "common/protocol/directorio_fichas.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;

TEST_CASE("DirectorioCabFichasValoresDeFabrica") {
  const RelayDeFicha relay;
  CHECK(relay.camino.nombre.empty());
  for (const std::uint8_t byte : relay.huella) {
    CHECK(byte == 0);
  }
  const FichaAnotada anotada;
  CHECK(anotada.puerto == 0);
  CHECK_FALSE(anotada.relay.has_value());
  CHECK(anotada.ms_al_relay == kSinMedir);
  const FichaPublica publica;
  CHECK(publica.version_de_protocolo == 0);
  CHECK_FALSE(publica.directo.has_value());
  CHECK_FALSE(publica.relay.has_value());
  CHECK(publica.ms_al_relay == kSinMedir);
  for (const std::uint8_t byte : publica.huella) {
    CHECK(byte == 0);
  }
}
