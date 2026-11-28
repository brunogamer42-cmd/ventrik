#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <vector>

#include "common/protocol/ping_publico.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;

static_assert(kTipoPingPublico == 0x50);
static_assert(kTipoPongPublico == 0x51);
static_assert(kVersionPingPublico == 1);
static_assert(kBytesPingPublico == 48);
static_assert(kBytesPongPublico == 18);
static_assert(kBytesPongPublico < kBytesPingPublico);
static_assert(kBytesPedidoDeComprobacion == 66);
static_assert(kMaximoBytesRespuestaDeComprobacion == 75);
static_assert(kMaximoIpsDePing == 4096);
static_assert(kMaximoPongsPorSegundo == 50);
static_assert(kPuertoMinimoDeOrigen == 1024);
static_assert(kComprobacionesPorMinutoPorIp == 6);
static_assert(kFirmasDeComprobacionPorMinuto == 20);
static_assert(std::is_same_v<decltype(PedidoDeComprobacion::desafio), std::array<std::uint8_t, 32>>);
static_assert(std::is_same_v<decltype(armar_ping_publico(1)), std::array<std::uint8_t, kBytesPingPublico>>);
static_assert(std::is_same_v<decltype(armar_pong_publico(1)), std::array<std::uint8_t, kBytesPongPublico>>);
static_assert(std::is_same_v<decltype(armar_pedido_de_comprobacion(PedidoDeComprobacion{})),
                             std::array<std::uint8_t, kBytesPedidoDeComprobacion>>);

TEST_CASE("PingPublicoCabValoresDeFabrica") {
  const PedidoDeComprobacion pedido;
  for (const std::uint8_t byte : pedido.desafio) {
    CHECK(byte == 0);
  }
  for (const std::uint8_t byte : pedido.huella) {
    CHECK(byte == 0);
  }
}
