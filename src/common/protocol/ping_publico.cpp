#include "common/protocol/ping_publico.h"

#include <algorithm>

#include "common/protocol/bytes.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/relay.h"

namespace ventrik::protocolo {
namespace {
bool todo_en_cero(gsl::span<const std::uint8_t> bytes) {
  return std::all_of(bytes.begin(), bytes.end(), [](std::uint8_t byte) { return byte == 0; });
}
}

std::array<std::uint8_t, kBytesPingPublico> armar_ping_publico(std::uint64_t numero) {
  std::array<std::uint8_t, kBytesPingPublico> resultado{};
  Escritor escritor;
  escritor.escribir_u8(kTipoPingPublico);
  escritor.escribir_u8(kVersionPingPublico);
  escritor.escribir_u64(numero);
  if (!escritor.ok() || escritor.datos().size() != 10U) {
    return resultado;
  }
  std::copy(escritor.datos().begin(), escritor.datos().end(), resultado.begin() + 8);
  return resultado;
}

std::optional<std::uint64_t> leer_ping_publico(gsl::span<const std::uint8_t> datos) {
  if (datos.size() != kBytesPingPublico) {
    return std::nullopt;
  }

  Lector lector(datos);
  const auto ceros = lector.leer_bytes(8);
  const auto tipo = lector.leer_u8();
  const auto version = lector.leer_u8();
  const auto numero = lector.leer_u64();
  const auto relleno = lector.leer_bytes(kBytesPingPublico - 18);
  if (!lector.ok() || !lector.terminado() || !todo_en_cero(ceros) || tipo != kTipoPingPublico ||
      version != kVersionPingPublico || !todo_en_cero(relleno) || numero == 0) {
    return std::nullopt;
  }
  return numero;
}

std::array<std::uint8_t, kBytesPongPublico> armar_pong_publico(std::uint64_t numero) {
  std::array<std::uint8_t, kBytesPongPublico> resultado{};
  Escritor escritor;
  escritor.escribir_u8(kTipoPongPublico);
  escritor.escribir_u8(kVersionPingPublico);
  escritor.escribir_u64(numero);
  if (!escritor.ok() || escritor.datos().size() != 10U) {
    return resultado;
  }
  std::copy(escritor.datos().begin(), escritor.datos().end(), resultado.begin() + 8);
  return resultado;
}

std::optional<std::uint64_t> leer_pong_publico(gsl::span<const std::uint8_t> datos) {
  if (datos.size() != kBytesPongPublico) {
    return std::nullopt;
  }

  Lector lector(datos);
  const auto ceros = lector.leer_bytes(8);
  const auto tipo = lector.leer_u8();
  const auto version = lector.leer_u8();
  const auto numero = lector.leer_u64();
  if (!lector.ok() || !lector.terminado() || !todo_en_cero(ceros) || tipo != kTipoPongPublico ||
      version != kVersionPingPublico || numero == 0) {
    return std::nullopt;
  }
  return numero;
}

std::array<std::uint8_t, kBytesPedidoDeComprobacion> armar_pedido_de_comprobacion(const PedidoDeComprobacion& pedido) {
  std::array<std::uint8_t, kBytesPedidoDeComprobacion> resultado{};
  Escritor escritor;
  escritor.escribir_u8(kSaludoComprobacion);
  escritor.escribir_u8(kVersionPingPublico);
  escritor.escribir_bytes(pedido.desafio);
  escritor.escribir_bytes(pedido.huella);
  std::copy(escritor.datos().begin(), escritor.datos().end(), resultado.begin());
  return resultado;
}

std::optional<PedidoDeComprobacion> leer_pedido_de_comprobacion(gsl::span<const std::uint8_t> datos) {
  if (datos.size() != kBytesPedidoDeComprobacion) {
    return std::nullopt;
  }

  Lector lector(datos);
  const auto clase = lector.leer_u8();
  const auto version = lector.leer_u8();
  const auto desafio = lector.leer_bytes(32);
  const auto huella = lector.leer_bytes(cifrado::Huella::Bytes{}.size());
  if (!lector.ok() || !lector.terminado() || clase != kSaludoComprobacion || version != kVersionPingPublico) {
    return std::nullopt;
  }

  PedidoDeComprobacion pedido;
  std::copy(desafio.begin(), desafio.end(), pedido.desafio.begin());
  std::copy(huella.begin(), huella.end(), pedido.huella.begin());
  return pedido;
}

std::vector<std::uint8_t> armar_respuesta_de_comprobacion(gsl::span<const std::uint8_t> firma) {
  if (firma.size() < 8 || firma.size() > kMaximoFirma) {
    return {};
  }

  Escritor escritor;
  escritor.escribir_u8(kSaludoComprobacion);
  escritor.escribir_u8(kVersionPingPublico);
  escritor.escribir_u8(static_cast<std::uint8_t>(firma.size()));
  escritor.escribir_bytes(firma);
  if (!escritor.ok()) {
    return {};
  }
  return std::move(escritor).soltar();
}

std::optional<std::vector<std::uint8_t>> leer_respuesta_de_comprobacion(gsl::span<const std::uint8_t> datos) {
  if (datos.size() < 3 || datos.size() > kMaximoBytesRespuestaDeComprobacion) {
    return std::nullopt;
  }

  Lector lector(datos);
  const auto clase = lector.leer_u8();
  const auto version = lector.leer_u8();
  const auto largo = lector.leer_u8();
  if (!lector.ok() || clase != kSaludoComprobacion || version != kVersionPingPublico) {
    return std::nullopt;
  }

  const std::size_t largo_firma = static_cast<std::size_t>(largo);
  if (largo_firma < 8 || largo_firma > kMaximoFirma || datos.size() != 3 + largo_firma) {
    return std::nullopt;
  }

  const auto firma = lector.leer_bytes(largo_firma);
  if (!lector.ok() || !lector.terminado()) {
    return std::nullopt;
  }
  return std::vector<std::uint8_t>(firma.begin(), firma.end());
}
}
