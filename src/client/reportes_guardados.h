#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <gsl/gsl>

#include "common/protocol/directorio.h"

namespace ventrik::cliente {
constexpr std::size_t kMaximoReportesGuardados = 20;
constexpr std::size_t kMaximoArchivoReportes = 7 + kMaximoReportesGuardados * (50 + protocolo::kMaximoBytesReporte);

enum class EstadoLocalDeReporte : std::uint8_t { pendiente = 1, enviado = 2 };

struct ReporteGuardado {
  EstadoLocalDeReporte estado = EstadoLocalDeReporte::pendiente;
  std::array<std::uint8_t, protocolo::kBytesSecretoDeReporte> secreto{};
  protocolo::TipoDeReporte tipo = protocolo::TipoDeReporte::algo_anda_mal;
  std::uint64_t creado_ms = 0;
  std::uint8_t intentos = 0;
  std::uint32_t numero = 0;
  protocolo::EstadoDeReporte ultimo_estado = protocolo::EstadoDeReporte::desconocido;
  std::vector<std::uint8_t> cuerpo;
};

std::vector<std::uint8_t> armar_reportes_guardados(const std::vector<ReporteGuardado>& reportes);
std::optional<std::vector<ReporteGuardado>> leer_reportes_guardados(gsl::span<const std::uint8_t> datos);
void agregar_reporte(std::vector<ReporteGuardado>& reportes, ReporteGuardado nuevo);
std::vector<ReporteGuardado> cargar_reportes(const std::wstring& carpeta);
bool guardar_reportes(const std::wstring& carpeta, const std::vector<ReporteGuardado>& reportes);
}
