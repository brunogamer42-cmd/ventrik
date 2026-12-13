#pragma once

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <gsl/gsl>

#include "client/registro_del_programa.h"

namespace ventrik::cliente {

enum class ComoSeCerro : std::uint8_t { bien = 1, sin_despedirse = 2, por_error = 3 };

struct MarcaLeida {
  ComoSeCerro como = ComoSeCerro::bien;
  std::uint32_t codigo = 0;
  std::vector<EventoAnotado> eventos;
};

constexpr std::uint32_t kFirmaDeCierre = 0x43524B56;
constexpr std::uint8_t kFormatoDeCierre = 1;
constexpr std::size_t kCabezaDeCierre = 11;
constexpr std::size_t kMaximoArchivoDeCierre = kCabezaDeCierre + kMaximoEventos * kBytesPorEvento;
constexpr const wchar_t* kArchivoDeCierre = L"\\cierre.dat";

std::vector<std::uint8_t> armar_marca(const MarcaLeida& marca);
std::optional<MarcaLeida> leer_marca(gsl::span<const std::uint8_t> datos);
void escribir_por_error(std::uint32_t codigo) noexcept;

class MarcaDeCierre {
 public:
  explicit MarcaDeCierre(const std::wstring& carpeta);
  ~MarcaDeCierre();
  MarcaDeCierre(const MarcaDeCierre&) = delete;
  MarcaDeCierre& operator=(const MarcaDeCierre&) = delete;

  const std::optional<MarcaLeida>& anterior() const { return anterior_; }
  void cerrar_bien();

 private:
  std::optional<MarcaLeida> anterior_;
  HANDLE archivo_ = INVALID_HANDLE_VALUE;
  LPTOP_LEVEL_EXCEPTION_FILTER filtro_anterior_ = nullptr;
};

}
