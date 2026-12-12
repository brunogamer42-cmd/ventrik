#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include <doctest/doctest.h>

#include "common/protocol/bytes.h"

namespace prueba {

inline std::vector<std::uint8_t> a_la(const std::vector<std::uint8_t>& bytes, std::uint16_t version) {
  ventrik::protocolo::Lector lector(bytes);
  ventrik::protocolo::Escritor escritor;
  const auto copiar = [&](std::size_t cuantos) { escritor.escribir_bytes(lector.leer_bytes(cuantos)); };
  const auto copiar_u8 = [&] {
    const std::uint8_t valor = lector.leer_u8();
    escritor.escribir_u8(valor);
    return std::size_t{valor};
  };
  const auto copiar_u16 = [&] {
    const std::uint16_t valor = lector.leer_u16();
    escritor.escribir_u16(valor);
    return std::size_t{valor};
  };
  const auto copiar_texto = [&] { copiar(copiar_u16()); };
  const auto copiar_direccion = [&] {
    CHECK(lector.leer_u8() == 4);
    if (version >= 12) {
      escritor.escribir_u8(4);
    }
    copiar(6);
  };
  copiar(4);
  CHECK(lector.leer_u16() == 15);
  escritor.escribir_u16(version);
  copiar(6);
  copiar_texto();
  for (std::size_t servidores = copiar_u8(); servidores > 0 && lector.ok(); --servidores) {
    copiar_direccion();
    copiar(32);
    copiar_texto();
    copiar(4);
    copiar_texto();
    copiar(8);
    copiar(8 * copiar_u8());
    for (std::size_t personas = copiar_u8(); personas > 0 && lector.ok(); --personas) {
      copiar_texto();
      copiar(2);
    }
    copiar(12);
    copiar(14 * copiar_u8());
    copiar(32 * copiar_u8());
    copiar(32 + 4 + 8);
    const std::uint8_t primero = lector.leer_u8();
    const std::uint8_t segundo = lector.leer_u8();
    if (version < 13) {
      CHECK(primero == 0);
      CHECK(segundo == 0);
    }
    if (version >= 12) {
      escritor.escribir_u8(primero);
      escritor.escribir_u8(segundo);
    }
    if (version >= 13) {
      copiar_texto();
    } else {
      lector.leer_bytes(lector.leer_u16());
    }
    lector.leer_bytes(8);
  }
  for (std::size_t ajustes = copiar_u16(); ajustes > 0 && lector.ok(); --ajustes) {
    copiar(2);
    copiar(copiar_u16());
  }
  for (std::size_t a_medias = copiar_u8(); a_medias > 0 && lector.ok(); --a_medias) {
    copiar_direccion();
    copiar(32 + 1 + 4 + 16 + 16);
    copiar_texto();
    copiar(8 + 32);
    copiar_texto();
  }
  for (std::size_t bajadas = copiar_u16(); bajadas > 0 && lector.ok(); --bajadas) {
    copiar_direccion();
    copiar(32 + 16 + 8 + 32);
    copiar_texto();
  }
  if (version == 13) {
    copiar(lector.restante() - 1);
    CHECK(lector.leer_u8() == 0);
  } else {
    CHECK(lector.leer_u8() == 0);
    CHECK(lector.leer_u8() == 0);
    if (version >= 12) {
      escritor.escribir_u8(0);
    }
  }
  REQUIRE(lector.terminado());
  REQUIRE(escritor.ok());
  return escritor.datos();
}

inline std::vector<std::uint8_t> a_la_11(const std::vector<std::uint8_t>& bytes) { return a_la(bytes, 11); }

inline std::vector<std::uint8_t> a_la_12(const std::vector<std::uint8_t>& bytes) { return a_la(bytes, 12); }

inline std::vector<std::uint8_t> a_la_13(const std::vector<std::uint8_t>& bytes) { return a_la(bytes, 13); }

}
