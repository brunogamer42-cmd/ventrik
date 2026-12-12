#include <atomic>
#include <chrono>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <vector>

#include <doctest/doctest.h>

#include "client/lista_del_directorio.h"

using ventrik::cliente::ListaBajada;
using ventrik::cliente::PasoDeLista;
using ventrik::cliente::ResultadoDeLista;
using ventrik::cliente::VueltaDeLista;

static_assert(ventrik::cliente::kPlazoDeLista == std::chrono::milliseconds(60000));
static_assert(ventrik::cliente::kCadaCuantoLaLista == std::chrono::minutes(5));
static_assert(ventrik::cliente::kMinimoTrasNegado == std::chrono::seconds(60));
static_assert(std::is_same_v<std::underlying_type_t<ResultadoDeLista>, std::uint8_t>);
static_assert(static_cast<int>(ResultadoDeLista::nueva) == 0);
static_assert(static_cast<int>(ResultadoDeLista::sin_cambios) == 1);
static_assert(static_cast<int>(ResultadoDeLista::negado) == 2);
static_assert(static_cast<int>(ResultadoDeLista::dificil) == 3);
static_assert(static_cast<int>(ResultadoDeLista::otra_version) == 4);
static_assert(static_cast<int>(ResultadoDeLista::sin_directorio) == 5);
static_assert(static_cast<int>(ResultadoDeLista::cortada) == 6);
static_assert(std::is_same_v<std::underlying_type_t<PasoDeLista>, std::uint8_t>);
static_assert(static_cast<int>(PasoDeLista::seguir) == 0);
static_assert(static_cast<int>(PasoDeLista::pedir) == 1);
static_assert(static_cast<int>(PasoDeLista::terminar) == 2);
static_assert(std::is_same_v<decltype(ListaBajada::resultado), ResultadoDeLista>);
static_assert(std::is_same_v<decltype(ListaBajada::version), std::uint64_t>);
static_assert(std::is_same_v<decltype(ListaBajada::fichas), std::vector<ventrik::protocolo::FichaPublica>>);
static_assert(std::is_same_v<decltype(ListaBajada::motivo), ventrik::protocolo::MotivoDirectorio>);
static_assert(std::is_same_v<decltype(ListaBajada::segundos_de_espera), std::uint32_t>);
static_assert(std::is_same_v<decltype(VueltaDeLista::bienvenida), bool>);
static_assert(std::is_same_v<decltype(VueltaDeLista::desafio), std::optional<ventrik::protocolo::RelayDesafio>>);
static_assert(std::is_same_v<decltype(VueltaDeLista::armado), std::optional<ventrik::protocolo::ArmadoDeLista>>);
static_assert(std::is_same_v<decltype(VueltaDeLista::fin), std::optional<ListaBajada>>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::hola_del_programa), ventrik::protocolo::HolaEnvuelto (*)()>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::atender_marco),
                             PasoDeLista (*)(VueltaDeLista&, const ventrik::protocolo::Marco&)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::calcular_prueba),
                             std::optional<std::uint64_t> (*)(const ventrik::protocolo::RelayDesafio&,
                                                              const ventrik::cifrado::Huella::Bytes&,
                                                              const std::atomic<bool>&)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::bajar_lista),
                             ListaBajada (*)(const ventrik::protocolo::RelayConocido&, std::uint64_t,
                                             const ventrik::red::Socket*, const std::atomic<bool>&)>);

TEST_CASE("CabeceraListaDelDirectorio") {
  const ListaBajada vacia;
  CHECK(vacia.resultado == ResultadoDeLista::sin_directorio);
  CHECK(vacia.version == 0);
  CHECK(vacia.fichas.empty());
  CHECK(vacia.motivo == ventrik::protocolo::MotivoDirectorio::demasiado_rapido);
  CHECK(vacia.segundos_de_espera == 0);
  const VueltaDeLista vuelta;
  CHECK_FALSE(vuelta.bienvenida);
  CHECK_FALSE(vuelta.desafio.has_value());
  CHECK_FALSE(vuelta.armado.has_value());
  CHECK_FALSE(vuelta.fin.has_value());
}
