#include <cstdint>
#include <optional>

#include "common/protocol/directorio_mensajes.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;

static_assert(DirectorioAnotar::kTipo == TipoMensaje::directorio_anotar, "112");
static_assert(DirectorioAnotado::kTipo == TipoMensaje::directorio_anotado, "113");
static_assert(DirectorioBaja::kTipo == TipoMensaje::directorio_baja, "114");
static_assert(DirectorioNegado::kTipo == TipoMensaje::directorio_negado, "122");

TEST_CASE("DirectorioCabMensajesValoresDeFabrica") {
  const DirectorioAnotar anotar;
  CHECK(anotar.firma.empty());
  CHECK(anotar.prueba_de_trabajo == 0);
  CHECK(anotar.ficha.puerto == 0);
  const DirectorioAnotado anotado;
  CHECK(anotado.estado == EstadoDeAnotacion::pendiente);
  CHECK(anotado.segundos_para_renovar == 0);
  CHECK_FALSE(anotado.ip_publica.has_value());
  const DirectorioBaja baja;
  CHECK(baja.firma.empty());
  const DirectorioNegado negado;
  CHECK(negado.pedido == TipoMensaje::ping);
  CHECK(negado.motivo == MotivoDirectorio::no_permitido);
  CHECK(negado.segundos_de_espera == 0);
}
