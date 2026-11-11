#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <gsl/gsl>

#include "common/red/red.h"

namespace ventrik::relay {

constexpr std::size_t kMaximoRegistroTls = 16384 + 2048;

class VigiaTls {
 public:
  bool pasar(gsl::span<const std::uint8_t> datos);

 private:
  std::array<std::uint8_t, 5> cabecera_{};
  std::size_t en_cabecera_ = 0;
  std::size_t falta_ = 0;
  bool primero_ = true;
  bool roto_ = false;
};

bool parece_dtls(gsl::span<const std::uint8_t> datos);
red::ClaveDeIp bloque_de(const red::Direccion& ip, std::uint8_t bits);
std::chrono::seconds segundos_de_bloqueo(std::uint32_t pedidos);
std::uint64_t vence_recortado(std::uint64_t vence_ms, std::uint64_t ahora_ms);
std::uint64_t ahora_ms_de_pared();
std::vector<red::Subred> redes_propias();
bool es_de_mi_red(const red::Direccion& ip, gsl::span<const red::Subred> redes, bool permitir_esta_pc);

inline bool cabe_por_bloques(gsl::span<const red::Direccion> usadas, const red::Direccion& nueva, std::size_t por_ip) {
  const std::array<std::uint8_t, 3> bits{64, 56, 48};
  for (std::size_t nivel = 0; nivel < bits.size(); ++nivel) {
    const red::ClaveDeIp clave = bloque_de(nueva, bits[nivel]);
    std::size_t iguales = 0;
    for (const red::Direccion& usada : usadas) {
      if (bloque_de(usada, bits[nivel]) == clave) {
        ++iguales;
      }
    }
    if (iguales >= (por_ip << nivel)) {
      return false;
    }
  }
  return true;
}

}
