#include "client/cierre.h"
#include "common/protocol/bytes.h"

#include <utility>

namespace ventrik::cliente {

std::vector<std::uint8_t> armar_marca(const MarcaLeida& marca) {
  if (marca.eventos.size() > kMaximoEventos) {
    return {};
  }
  const std::vector<std::uint8_t> eventos = armar_eventos(marca.eventos);
  protocolo::Escritor escritor;
  escritor.escribir_u32(kFirmaDeCierre);
  escritor.escribir_u8(kFormatoDeCierre);
  escritor.escribir_u8(static_cast<std::uint8_t>(marca.como));
  escritor.escribir_u32(marca.codigo);
  escritor.escribir_u8(static_cast<std::uint8_t>(marca.eventos.size()));
  escritor.escribir_bytes(eventos);
  return std::move(escritor).soltar();
}

std::optional<MarcaLeida> leer_marca(gsl::span<const std::uint8_t> datos) {
  if (datos.size() < kCabezaDeCierre || datos.size() > kMaximoArchivoDeCierre) {
    return std::nullopt;
  }
  protocolo::Lector lector(datos);
  const std::uint32_t firma = lector.leer_u32();
  const std::uint8_t formato = lector.leer_u8();
  const std::uint8_t como_byte = lector.leer_u8();
  const std::uint32_t codigo = lector.leer_u32();
  const std::uint8_t cantidad_byte = lector.leer_u8();
  if (!lector.ok() || firma != kFirmaDeCierre || formato != kFormatoDeCierre) {
    return std::nullopt;
  }
  if (como_byte < 1 || como_byte > 3) {
    return std::nullopt;
  }
  const std::size_t cantidad = static_cast<std::size_t>(cantidad_byte);
  if (cantidad > kMaximoEventos) {
    return std::nullopt;
  }
  const std::size_t largo_esperado = kCabezaDeCierre + cantidad * kBytesPorEvento;
  if (datos.size() != largo_esperado) {
    return std::nullopt;
  }
  const gsl::span<const std::uint8_t> resto = lector.leer_bytes(cantidad * kBytesPorEvento);
  if (!lector.ok()) {
    return std::nullopt;
  }
  MarcaLeida marca;
  marca.como = static_cast<ComoSeCerro>(como_byte);
  marca.codigo = codigo;
  auto eventos = leer_eventos(resto, cantidad);
  if (eventos.has_value()) {
    marca.eventos = std::move(*eventos);
  }
  return marca;
}

}
