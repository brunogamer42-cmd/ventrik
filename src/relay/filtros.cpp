#include "relay/filtros.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "common/protocol/caminos.h"

namespace ventrik::relay {

bool VigiaTls::pasar(gsl::span<const std::uint8_t> datos) {
  if (roto_) {
    return false;
  }
  std::size_t i = 0;
  while (i < datos.size()) {
    if (falta_ > 0) {
      std::size_t saltar = std::min(falta_, datos.size() - i);
      falta_ -= saltar;
      i += saltar;
      continue;
    }
    cabecera_[en_cabecera_++] = datos[i];
    ++i;
    if (en_cabecera_ == 5) {
      std::uint8_t tipo = cabecera_[0];
      if (primero_) {
        if (tipo != 22) {
          roto_ = true;
          return false;
        }
      } else if (tipo < 20 || tipo > 23) {
        roto_ = true;
        return false;
      }
      if (cabecera_[1] != 3 || cabecera_[2] < 1 || cabecera_[2] > 4) {
        roto_ = true;
        return false;
      }
      std::size_t largo = (static_cast<std::size_t>(cabecera_[3]) << 8) | static_cast<std::size_t>(cabecera_[4]);
      if (largo == 0 || largo > kMaximoRegistroTls) {
        roto_ = true;
        return false;
      }
      falta_ = largo;
      en_cabecera_ = 0;
      primero_ = false;
    }
  }
  return true;
}

bool parece_dtls(gsl::span<const std::uint8_t> datos) {
  if (datos.size() < 13) {
    return false;
  }
  if (datos[0] < 20 || datos[0] > 25) {
    return false;
  }
  if (datos[1] != 0xFE) {
    return false;
  }
  if (datos[2] != 0xFD && datos[2] != 0xFF) {
    return false;
  }
  std::size_t largo = (static_cast<std::size_t>(datos[11]) << 8) | static_cast<std::size_t>(datos[12]);
  return largo + 13 <= datos.size();
}

red::ClaveDeIp bloque_de(const red::Direccion& ip, std::uint8_t bits) {
  red::ClaveDeIp clave = red::clave_de_ip(red::normalizada(ip));
  bool primeros_en_cero = std::all_of(clave.begin(), clave.begin() + 10, [](std::uint8_t byte) { return byte == 0; });
  bool es_ipv4 = primeros_en_cero && clave[10] == 0xFF && clave[11] == 0xFF;
  std::size_t total = 0;
  if (es_ipv4) {
    total = 96 + std::min<std::size_t>(bits, 32);
  } else {
    total = std::min<std::size_t>(bits, 128);
  }
  std::size_t indice = total / 8;
  std::size_t resto = total % 8;
  if (resto == 0) {
    for (std::size_t i = indice; i < clave.size(); ++i) {
      clave[i] = 0;
    }
  } else {
    std::uint8_t mascara = static_cast<std::uint8_t>(0xFFu << (8u - static_cast<unsigned int>(resto)));
    clave[indice] = static_cast<std::uint8_t>(clave[indice] & mascara);
    for (std::size_t i = indice + 1; i < clave.size(); ++i) {
      clave[i] = 0;
    }
  }
  return clave;
}

std::chrono::seconds segundos_de_bloqueo(std::uint32_t pedidos) {
  return std::chrono::seconds{std::min(pedidos, 3600u)};
}

std::uint64_t vence_recortado(std::uint64_t vence_ms, std::uint64_t ahora_ms) {
  constexpr std::uint64_t kTreintaDias = 2592000000ull;
  std::uint64_t tope = ahora_ms + kTreintaDias;
  if (vence_ms == 0 || vence_ms > tope) {
    return tope;
  }
  if (vence_ms <= ahora_ms) {
    return 0;
  }
  return vence_ms;
}

std::uint64_t ahora_ms_de_pared() {
  FILETIME tiempo{};
  GetSystemTimeAsFileTime(&tiempo);
  std::uint64_t valor = (static_cast<std::uint64_t>(tiempo.dwHighDateTime) << 32) |
                        static_cast<std::uint64_t>(tiempo.dwLowDateTime);
  return valor / 10000ull - 11644473600000ull;
}

std::vector<red::Subred> redes_propias() {
  std::vector<red::Subred> redes;
  for (const red::Placa& placa : red::placas()) {
    for (const red::IpDePlaca& ip : placa.ips) {
      redes.push_back(ip.red);
    }
  }
  return redes;
}

bool es_de_mi_red(const red::Direccion& ip, gsl::span<const red::Subred> redes, bool permitir_esta_pc) {
  red::Direccion copia = ip;
  copia.puerto = red::kPuertoRelay;
  if (!protocolo::es_direccion_aceptable(copia, protocolo::ReglasDeEnlace{{}, permitir_esta_pc})) {
    return true;
  }
  return std::any_of(redes.begin(), redes.end(),
                     [&copia](const red::Subred& subred) { return red::en_la_subred(copia, subred); });
}

}
