#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include <gsl/gsl>

#include "common/cifrado/huella.h"

struct sqlite3;

namespace ventrik::directorio {
constexpr int kVersionBaseDirectorio = 1;
constexpr std::size_t kMaximoReportes = 10000;
constexpr std::uint64_t kMaximoBytesDeReportes = 52428800;
constexpr std::size_t kMaximoNombresConocidos = 10000;
constexpr std::uint64_t kMsNombreConocido = 2592000000;

enum class VeredictoDeNombre { libre, mismo, imita_a_otro, gana_al_imitador, error };

struct NombreConocido {
  std::string nombre;
  cifrado::Huella::Bytes huella{};
};

class BaseDirectorio {
 public:
  static std::unique_ptr<BaseDirectorio> abrir(const std::wstring& archivo);
  ~BaseDirectorio();
  BaseDirectorio(const BaseDirectorio&) = delete;
  BaseDirectorio& operator=(const BaseDirectorio&) = delete;

  int version();
  VeredictoDeNombre revisar_nombre(std::string_view nombre, const cifrado::Huella::Bytes& huella, std::uint64_t ahora_ms);
  bool anotar_nombres(gsl::span<const NombreConocido> nombres, std::uint64_t ahora_ms);
  std::size_t borrar_nombres_viejos(std::uint64_t ahora_ms);

 private:
  struct Llave {
    explicit Llave() = default;
  };

 public:
  BaseDirectorio(Llave, sqlite3* base);

 private:
  sqlite3* base_;
};
}
