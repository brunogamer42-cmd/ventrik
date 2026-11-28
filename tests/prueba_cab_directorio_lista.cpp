#include <cstdint>
#include <type_traits>
#include <vector>

#include "common/protocol/directorio_lista.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;

static_assert(DirectorioPedirLista::kTipo == TipoMensaje::directorio_pedir_lista, "115");
static_assert(DirectorioParteDeLista::kTipo == TipoMensaje::directorio_parte_de_lista, "116");
static_assert(DirectorioSinCambios::kTipo == TipoMensaje::directorio_sin_cambios, "117");

TEST_CASE("DirectorioCabListaValoresDeFabrica") {
  const DirectorioPedirLista pedido;
  CHECK(pedido.version == 0);
  CHECK(pedido.prueba_de_trabajo == 0);
  const DirectorioParteDeLista parte;
  CHECK(parte.version == 0);
  CHECK(parte.parte == 0);
  CHECK(parte.total == 0);
  CHECK(parte.fichas.empty());
  const DirectorioSinCambios sin_cambios;
  CHECK(sin_cambios.version == 0);
  CHECK(std::is_constructible<ArmadoDeLista, ReglasDeEnlace>::value);
}
