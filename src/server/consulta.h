#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <limits>
#include <string>

#include <gsl/gsl>
#include <sqlite3.h>

namespace ventrik::servidor {

class Consulta {
 public:
  Consulta(sqlite3* base, const char* sql) : propia_(true) {
    if (sqlite3_prepare_v2(base, sql, -1, &consulta_, nullptr) != SQLITE_OK) {
      sqlite3_finalize(consulta_);
      consulta_ = nullptr;
    }
  }
  explicit Consulta(sqlite3_stmt* preparada) : consulta_(preparada) {}
  ~Consulta() { propia_ ? sqlite3_finalize(consulta_) : sqlite3_reset(consulta_); }
  Consulta(const Consulta&) = delete;
  Consulta& operator=(const Consulta&) = delete;

  Consulta& texto(int lugar, const std::string& valor) {
    if (consulta_ != nullptr &&
        sqlite3_bind_text(consulta_, lugar, valor.data(), static_cast<int>(valor.size()),
                          SQLITE_TRANSIENT) != SQLITE_OK) {
      bien_ = false;
    }
    return *this;
  }

  Consulta& bytes(int lugar, gsl::span<const std::uint8_t> valor) {
    if (consulta_ != nullptr && sqlite3_bind_blob(consulta_, lugar, valor.data(), static_cast<int>(valor.size()),
                                                  SQLITE_TRANSIENT) != SQLITE_OK) {
      bien_ = false;
    }
    return *this;
  }

  Consulta& entero(int lugar, std::int64_t valor) {
    if (consulta_ != nullptr && sqlite3_bind_int64(consulta_, lugar, valor) != SQLITE_OK) {
      bien_ = false;
    }
    return *this;
  }

  int paso() { return consulta_ != nullptr && bien_ ? sqlite3_step(consulta_) : SQLITE_ERROR; }

  std::int64_t columna_entero(int columna) { return sqlite3_column_int64(consulta_, columna); }

  gsl::span<const std::uint8_t> columna_blob(int columna) {
    const void* datos = sqlite3_column_blob(consulta_, columna);
    const int largo = sqlite3_column_bytes(consulta_, columna);
    if (datos == nullptr || largo <= 0) {
      return {};
    }
    return gsl::span<const std::uint8_t>(static_cast<const std::uint8_t*>(datos), static_cast<std::size_t>(largo));
  }

  bool columna_bytes(int columna, gsl::span<std::uint8_t> destino) {
    const auto bytes = columna_blob(columna);
    if (bytes.empty() || bytes.size() != destino.size()) {
      return false;
    }
    std::copy(bytes.begin(), bytes.end(), destino.begin());
    return true;
  }

  std::string columna_texto(int columna) {
    const unsigned char* datos = sqlite3_column_text(consulta_, columna);
    const int largo = sqlite3_column_bytes(consulta_, columna);
    if (datos == nullptr || largo <= 0) {
      return {};
    }
    const gsl::span<const unsigned char> bytes(datos, static_cast<std::size_t>(largo));
    return std::string(bytes.begin(), bytes.end());
  }

 private:
  sqlite3_stmt* consulta_ = nullptr;
  bool propia_ = false;
  bool bien_ = true;
};

inline bool ejecutar(sqlite3* base, const char* sql) {
  return sqlite3_exec(base, sql, nullptr, nullptr, nullptr) == SQLITE_OK;
}

inline std::uint64_t ahora_ms() {
  const auto desde_1970 = std::chrono::system_clock::now().time_since_epoch();
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(desde_1970).count());
}

constexpr auto kMaximoMs = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());

}
