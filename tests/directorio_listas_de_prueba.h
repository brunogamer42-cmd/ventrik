#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "directorio_fichas_de_prueba.h"
#include "directorio_mensajes_de_prueba.h"
#include "common/protocol/directorio_lista.h"

namespace directorio_de_prueba {

inline ventrik::cifrado::Huella::Bytes huella_numero(std::size_t numero) {
  ventrik::cifrado::Huella::Bytes huella = huella_de(7);
  huella[0] = static_cast<std::uint8_t>(numero & 0xFF);
  huella[1] = static_cast<std::uint8_t>((numero >> 8) & 0xFF);
  return huella;
}

inline ventrik::protocolo::FichaPublica publica_numero(std::size_t numero) {
  ventrik::protocolo::FichaPublica publica = publica_directa();
  publica.huella = huella_numero(numero);
  return publica;
}

inline ventrik::protocolo::FichaPublica publica_maxima_numero(std::size_t numero) {
  ventrik::protocolo::FichaPublica publica = publica_maxima();
  publica.huella = huella_numero(numero);
  return publica;
}

inline std::vector<ventrik::protocolo::FichaPublica> fichas_numeradas(std::size_t cantidad, bool maximas) {
  std::vector<ventrik::protocolo::FichaPublica> fichas;
  for (std::size_t i = 0; i < cantidad; ++i) {
    fichas.push_back(maximas ? publica_maxima_numero(i) : publica_numero(i));
  }
  return fichas;
}

inline std::vector<Bytes> partes_a_mano(std::uint64_t version, const std::vector<ventrik::protocolo::FichaPublica>& fichas,
                                        std::size_t por_parte) {
  std::vector<Bytes> cuerpos;
  const std::size_t total = std::max<std::size_t>(1, (fichas.size() + por_parte - 1) / por_parte);
  for (std::size_t parte = 0; parte < total; ++parte) {
    ventrik::protocolo::DirectorioParteDeLista mensaje;
    mensaje.version = version;
    mensaje.parte = static_cast<std::uint16_t>(parte);
    mensaje.total = static_cast<std::uint16_t>(total);
    const std::size_t desde = std::min(fichas.size(), parte * por_parte);
    const std::size_t hasta = std::min(fichas.size(), desde + por_parte);
    mensaje.fichas.assign(fichas.begin() + static_cast<std::ptrdiff_t>(desde),
                          fichas.begin() + static_cast<std::ptrdiff_t>(hasta));
    cuerpos.push_back(cuerpo_de(mensaje));
  }
  return cuerpos;
}

inline Bytes parte_cruda(std::uint64_t version, std::uint16_t parte, std::uint16_t total, std::uint16_t cantidad,
                         const Bytes& fichas) {
  ventrik::protocolo::Escritor escritor;
  escritor.escribir_u64(version);
  escritor.escribir_u16(parte);
  escritor.escribir_u16(total);
  escritor.escribir_u16(cantidad);
  escritor.escribir_bytes(fichas);
  REQUIRE(escritor.ok());
  return escritor.datos();
}

}
