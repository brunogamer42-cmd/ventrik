#include <chrono>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <doctest/doctest.h>

#include "client/ping_de_explorar.h"

using ventrik::cliente::ClaveDeRelay;
using ventrik::cliente::PingsDeExplorar;
using ventrik::cliente::TopeDeRelays;

static_assert(ventrik::cliente::kEntrePings == std::chrono::milliseconds(200));
static_assert(ventrik::cliente::kEsperaDePing == std::chrono::milliseconds(2000));
static_assert(ventrik::cliente::kPlazoPingRelay == std::chrono::milliseconds(3000));
static_assert(ventrik::cliente::kVentanaDeRelays == std::chrono::minutes(5));
static_assert(ventrik::cliente::kMaximoRelaysPorVentana == 16);
static_assert(ventrik::cliente::kMaximoPingsGuardados == 256);
static_assert(ventrik::cliente::kPingsDirectos == 3);
static_assert(std::is_same_v<ClaveDeRelay, std::pair<ventrik::cifrado::Huella::Bytes, std::string>>);
static_assert(std::is_same_v<decltype(PingsDeExplorar::directos), std::map<ventrik::cifrado::Huella::Bytes, std::uint16_t>>);
static_assert(std::is_same_v<decltype(PingsDeExplorar::relays), std::map<ClaveDeRelay, std::uint16_t>>);
static_assert(std::is_default_constructible_v<TopeDeRelays>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::clave_de_relay),
                             ClaveDeRelay (*)(const ventrik::protocolo::RelayDeFicha&)>);
static_assert(std::is_same_v<decltype(&TopeDeRelays::siguiente),
                             std::optional<ventrik::protocolo::RelayDeFicha> (TopeDeRelays::*)(
                                 const std::vector<ventrik::protocolo::RelayDeFicha>&,
                                 ventrik::cliente::InstanteDeExplorar)>);
static_assert(std::is_same_v<decltype(&TopeDeRelays::proximo),
                             std::optional<ventrik::cliente::InstanteDeExplorar> (TopeDeRelays::*)(
                                 const std::vector<ventrik::protocolo::RelayDeFicha>&,
                                 ventrik::cliente::InstanteDeExplorar) const>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::ping_de),
                             std::uint16_t (*)(const ventrik::protocolo::FichaPublica&, const PingsDeExplorar&)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::medir_directo),
                             std::optional<std::uint16_t> (*)(const ventrik::red::Direccion&,
                                                              const ventrik::red::Socket*)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::medir_relay),
                             std::optional<std::uint16_t> (*)(const ventrik::protocolo::RelayDeFicha&,
                                                              const ventrik::red::Socket*)>);

TEST_CASE("CabeceraPingDeExplorar") {
  const PingsDeExplorar vacios;
  CHECK(vacios.directos.empty());
  CHECK(vacios.relays.empty());
}
