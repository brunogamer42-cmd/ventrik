#include <chrono>
#include <optional>
#include <type_traits>

#include "client/codigo_por_relay.h"
#include "client/relay_elegido.h"
#include <doctest/doctest.h>

namespace {
namespace cliente = ventrik::cliente;
namespace protocolo = ventrik::protocolo;

static_assert(std::is_same<decltype(&cliente::elegir_relay),
                           std::optional<protocolo::Camino> (*)(const cliente::Guardados&,
                                                                const std::optional<protocolo::RelayConocido>&,
                                                                const cliente::ServidorGuardado*)>::value,
              "elegir_relay");
static_assert(std::is_same<decltype(&cliente::relay_para_codigo),
                           std::optional<protocolo::RelayConocido> (*)(const cliente::Guardados&)>::value,
              "relay_para_codigo");
static_assert(std::is_same<decltype(&cliente::recordar_relay),
                           void (*)(cliente::Guardados&, const protocolo::RelayConocido&)>::value,
              "recordar_relay");

static_assert(std::is_same<decltype(&cliente::buscar_codigo),
                           cliente::CodigoEncontrado (*)(const protocolo::RelayConocido&, const protocolo::CodigoCorto&,
                                                         std::chrono::milliseconds, const ventrik::red::Socket*)>::value,
              "buscar_codigo");

}

TEST_CASE("Relay elegido: firmas") {
  CHECK(true);
}

TEST_CASE("Codigo por relay: firmas y lo que vale de entrada") {
  const cliente::CodigoEncontrado nada{};
  CHECK(nada.busqueda == cliente::Busqueda::sin_relay);
  CHECK(nada.huella_servidor == ventrik::cifrado::Huella::Bytes{});
}
