#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/huella.h"
#include "common/protocol/bytes.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_fichas.h"
#include "common/protocol/mensajes.h"
#include "common/protocol/pedidos.h"
#include "common/red/red.h"

namespace ventrik::protocolo {
struct DirectorioAnotar {
  static constexpr TipoMensaje kTipo = TipoMensaje::directorio_anotar;
  std::array<std::uint8_t, kBytesClavePublica> clave{};
  std::vector<std::uint8_t> firma;
  std::uint64_t prueba_de_trabajo = 0;
  FichaAnotada ficha;
};

struct DirectorioAnotado {
  static constexpr TipoMensaje kTipo = TipoMensaje::directorio_anotado;
  EstadoDeAnotacion estado = EstadoDeAnotacion::pendiente;
  std::uint16_t segundos_para_renovar = 0;
  std::optional<red::Direccion> ip_publica;
};

struct DirectorioBaja {
  static constexpr TipoMensaje kTipo = TipoMensaje::directorio_baja;
  std::array<std::uint8_t, kBytesClavePublica> clave{};
  std::vector<std::uint8_t> firma;
};

struct DirectorioNegado {
  static constexpr TipoMensaje kTipo = TipoMensaje::directorio_negado;
  TipoMensaje pedido = TipoMensaje::ping;
  MotivoDirectorio motivo = MotivoDirectorio::no_permitido;
  std::uint32_t segundos_de_espera = 0;
};

std::vector<std::uint8_t> lo_que_se_firma(std::string_view etiqueta, const cifrado::Huella::Bytes& huella,
                                          gsl::span<const std::uint8_t> desafio);
bool permitido_en_directorio(TipoMensaje tipo, LadoDeDirectorio quien_manda);

#define VENTRIK_MENSAJE(Tipo)                             \
  void escribir(Escritor& escritor, const Tipo& mensaje); \
  void leer(Lector& lector, Tipo& mensaje);

VENTRIK_MENSAJE(DirectorioAnotar)
VENTRIK_MENSAJE(DirectorioAnotado)
VENTRIK_MENSAJE(DirectorioBaja)
VENTRIK_MENSAJE(DirectorioNegado)

#undef VENTRIK_MENSAJE
}
