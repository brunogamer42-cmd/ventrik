#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>

#include "relay/opciones.h"

namespace ventrik::relay {

class CubetaDeBytes {
 public:
  CubetaDeBytes() = default;
  CubetaDeBytes(std::uint64_t por_segundo, Instante ahora)
      : por_segundo_(por_segundo),
        fichas_(static_cast<std::int64_t>(por_segundo)),
        ultima_(ahora) {}
  void cambiar(std::uint64_t por_segundo, Instante ahora) {
    llenar(ahora);
    por_segundo_ = por_segundo;
    fichas_ = std::min<std::int64_t>(fichas_, static_cast<std::int64_t>(por_segundo));
    ultima_ = ahora;
  }
  std::uint64_t disponible(Instante ahora) {
    llenar(ahora);
    if (fichas_ > 0) {
      return static_cast<std::uint64_t>(fichas_);
    }
    return 0;
  }
  void gastar(std::uint64_t bytes) {
    const std::uint64_t gasto = std::min<std::uint64_t>(bytes, por_segundo_ * 2u);
    const std::int64_t piso = -static_cast<std::int64_t>(por_segundo_);
    fichas_ = std::max<std::int64_t>(fichas_ - static_cast<std::int64_t>(gasto), piso);
  }
  bool en_deuda(Instante ahora) {
    llenar(ahora);
    return fichas_ < 0;
  }
  std::chrono::milliseconds hasta_tener(std::uint64_t bytes, Instante ahora) {
    llenar(ahora);
    if (fichas_ >= 0 && static_cast<std::uint64_t>(fichas_) >= bytes) {
      return std::chrono::milliseconds(0);
    }
    if (por_segundo_ == 0) {
      return std::chrono::milliseconds(1000);
    }
    const std::uint64_t limite = por_segundo_ * 2u;
    std::uint64_t falta = 0;
    if (fichas_ >= 0) {
      const std::uint64_t fichas_u = static_cast<std::uint64_t>(fichas_);
      falta = bytes - fichas_u;
    } else {
      const std::uint64_t deuda = static_cast<std::uint64_t>(-fichas_);
      if (bytes > limite) {
        return std::chrono::milliseconds(2000);
      }
      falta = bytes + deuda;
    }
    if (falta > limite) {
      return std::chrono::milliseconds(2000);
    }
    const std::uint64_t ms = (falta * 1000u + por_segundo_ - 1u) / por_segundo_;
    const std::uint64_t resultado = std::min<std::uint64_t>(ms, 2000u);
    return std::chrono::milliseconds(static_cast<std::chrono::milliseconds::rep>(resultado));
  }

 private:
  void llenar(Instante ahora) {
    if (ahora <= ultima_) {
      return;
    }
    std::int64_t micro = static_cast<std::int64_t>(std::chrono::duration_cast<std::chrono::microseconds>(ahora - ultima_).count());
    if (micro > 1000000) {
      micro = 1000000;
    }
    const std::uint64_t micros = static_cast<std::uint64_t>(micro);
    const std::uint64_t suma = por_segundo_ * micros / 1000000u;
    if (suma == 0) {
      return;
    }
    fichas_ = std::min<std::int64_t>(fichas_ + static_cast<std::int64_t>(suma), static_cast<std::int64_t>(por_segundo_));
    ultima_ = ahora;
  }

  std::uint64_t por_segundo_ = 0;
  std::int64_t fichas_ = 0;
  Instante ultima_{};
};

class CuotaDiaria {
 public:
  explicit CuotaDiaria(std::uint64_t tope = 0) : tope_(tope) {}
  bool sumar(std::uint64_t bytes, Instante ahora) {
    renovar(ahora);
    if (!desde_) {
      desde_ = ahora;
    }
    if (bytes > UINT64_MAX - usados_) {
      usados_ = UINT64_MAX;
    } else {
      usados_ += bytes;
    }
    return !agotada(ahora);
  }
  bool agotada(Instante ahora) {
    renovar(ahora);
    return tope_ != 0 && usados_ >= tope_;
  }
  std::uint64_t usados(Instante ahora) {
    renovar(ahora);
    return usados_;
  }

 private:
  void renovar(Instante ahora) {
    if (desde_ && ahora - *desde_ >= std::chrono::hours(24)) {
      usados_ = 0;
      desde_.reset();
    }
  }

  std::uint64_t tope_;
  std::uint64_t usados_ = 0;
  std::optional<Instante> desde_;
};

}

