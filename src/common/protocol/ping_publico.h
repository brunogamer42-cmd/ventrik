#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/huella.h"

namespace ventrik::protocolo {
constexpr std::uint8_t kTipoPingPublico = 0x50;
constexpr std::uint8_t kTipoPongPublico = 0x51;
constexpr std::uint8_t kVersionPingPublico = 1;
constexpr std::size_t kBytesPingPublico = 48;
constexpr std::size_t kBytesPongPublico = 18;
constexpr std::size_t kBytesPedidoDeComprobacion = 66;
constexpr std::size_t kMaximoBytesRespuestaDeComprobacion = 75;
constexpr std::size_t kMaximoIpsDePing = 4096;
constexpr std::size_t kMaximoPongsPorSegundo = 50;
constexpr std::uint16_t kPuertoMinimoDeOrigen = 1024;
constexpr std::size_t kComprobacionesPorMinutoPorIp = 6;
constexpr std::size_t kFirmasDeComprobacionPorMinuto = 20;

struct PedidoDeComprobacion {
  std::array<std::uint8_t, 32> desafio{};
  cifrado::Huella::Bytes huella{};
};

std::array<std::uint8_t, kBytesPingPublico> armar_ping_publico(std::uint64_t numero);
std::optional<std::uint64_t> leer_ping_publico(gsl::span<const std::uint8_t> datos);
std::array<std::uint8_t, kBytesPongPublico> armar_pong_publico(std::uint64_t numero);
std::optional<std::uint64_t> leer_pong_publico(gsl::span<const std::uint8_t> datos);
std::array<std::uint8_t, kBytesPedidoDeComprobacion> armar_pedido_de_comprobacion(const PedidoDeComprobacion& pedido);
std::optional<PedidoDeComprobacion> leer_pedido_de_comprobacion(gsl::span<const std::uint8_t> datos);
std::vector<std::uint8_t> armar_respuesta_de_comprobacion(gsl::span<const std::uint8_t> firma);
std::optional<std::vector<std::uint8_t>> leer_respuesta_de_comprobacion(gsl::span<const std::uint8_t> datos);
}
