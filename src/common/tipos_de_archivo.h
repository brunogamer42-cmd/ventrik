#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <gsl/gsl>

#include "common/protocol/pedidos.h"

namespace ventrik::tipos {
constexpr std::size_t kBytesParaReconocer = 4096;
constexpr std::size_t kMaximoCaracteresNombreArchivo = 255;
constexpr std::size_t kMaximoCaracteresRuta = 240;

enum class Real : std::uint8_t {
  desconocido,
  programa,
  zip,
  rar4,
  rar5,
  siete_z,
  pdf,
  png,
  jpeg,
  gif,
  webp,
  bmp,
  wav,
  mp3,
  ogg,
  flac,
  mp4,
  matroska,
  avi,
  ole,
  texto
};

struct Reconocido {
  Real real = Real::desconocido;
  protocolo::TipoArchivo tipo = protocolo::TipoArchivo::otro;
};

Reconocido reconocer(gsl::span<const std::uint8_t> cabecera);

bool es_comprimido(Real real);

enum class Contrasena : std::uint8_t { no, si, no_se_sabe };

Contrasena contrasena_por_cabecera(Real real, gsl::span<const std::uint8_t> cabecera);

bool es_nombre_de_archivo_valido(std::string_view nombre);

std::string extension_final(std::string_view nombre);

bool es_tipo_prohibido(std::string_view nombre);

bool es_peligroso(std::string_view nombre);

bool se_puede_bajar_solo(std::string_view nombre);

std::string con_extension_real(std::string_view nombre, Real real);

std::wstring acortar_nombre(std::wstring_view nombre, std::size_t maximo_caracteres);

}
