#include <cstdint>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include "common/protocol/lista_del_servidor.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;

static_assert(kMaximoEstadosDeLista == kMaximoDirectoriosAgregados + 1, "");
static_assert(kUltimoEstadoDeLista == 12, "");
static_assert(static_cast<std::uint8_t>(EstadoDeLista::esperando) == 1, "");
static_assert(static_cast<std::uint8_t>(EstadoDeLista::ficha_invalida) == kUltimoEstadoDeLista, "");
static_assert(PedirConfigDeLista::kTipo == TipoMensaje::pedir_config_de_lista, "");
static_assert(CambiarConfigDeLista::kTipo == TipoMensaje::cambiar_config_de_lista, "");
static_assert(ConfigDeListaDelServidor::kTipo == TipoMensaje::config_de_lista, "");
static_assert(std::is_same<decltype(EstadoEnDirectorio::motivo), std::optional<MotivoDirectorio>>::value, "");
static_assert(std::is_same<decltype(ConfigDeListaDelServidor::estados), std::vector<EstadoEnDirectorio>>::value, "");
static_assert(std::is_same<decltype(CambiarConfigDeLista::config), ConfigDeLista>::value, "");

TEST_CASE("ListaDelServidorCabeceraDeclara") {
  const EstadoEnDirectorio estado;
  CHECK(estado.estado == EstadoDeLista::esperando);
  CHECK_FALSE(estado.motivo.has_value());
  CHECK(estado.segundos == 0);
  CHECK_FALSE(std::string(kEnlaceDirectorioOficial).empty());
  CHECK(kMaximoEstadosDeLista == 9);
}
