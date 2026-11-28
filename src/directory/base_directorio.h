#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

struct sqlite3;

namespace ventrik::directorio {
constexpr int kVersionBaseDirectorio = 1;
constexpr std::size_t kMaximoReportes = 10000;
constexpr std::uint64_t kMaximoBytesDeReportes = 52428800;
constexpr std::size_t kMaximoNombresConocidos = 10000;
constexpr std::uint64_t kMsNombreConocido = 2592000000;

class BaseDirectorio {
 public:
  static std::unique_ptr<BaseDirectorio> abrir(const std::wstring& archivo);
  ~BaseDirectorio();
  BaseDirectorio(const BaseDirectorio&) = delete;
  BaseDirectorio& operator=(const BaseDirectorio&) = delete;

  int version();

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
