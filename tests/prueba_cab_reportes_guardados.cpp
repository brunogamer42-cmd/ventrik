#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include <gsl/gsl>

#include <doctest/doctest.h>

#include "client/reportes_guardados.h"

using ventrik::cliente::EstadoLocalDeReporte;
using ventrik::cliente::ReporteGuardado;

static_assert(ventrik::cliente::kMaximoReportesGuardados == 20);
static_assert(ventrik::cliente::kMaximoArchivoReportes ==
              7 + ventrik::cliente::kMaximoReportesGuardados * (50 + ventrik::protocolo::kMaximoBytesReporte));
static_assert(ventrik::cliente::kMaximoArchivoReportes == 7 + 20 * (50 + 40960));
static_assert(static_cast<int>(EstadoLocalDeReporte::pendiente) == 1);
static_assert(static_cast<int>(EstadoLocalDeReporte::enviado) == 2);
static_assert(std::is_same_v<std::underlying_type_t<EstadoLocalDeReporte>, std::uint8_t>);
static_assert(std::is_same_v<decltype(ReporteGuardado::estado), EstadoLocalDeReporte>);
static_assert(std::is_same_v<decltype(ReporteGuardado::secreto),
                             std::array<std::uint8_t, ventrik::protocolo::kBytesSecretoDeReporte>>);
static_assert(std::is_same_v<decltype(ReporteGuardado::tipo), ventrik::protocolo::TipoDeReporte>);
static_assert(std::is_same_v<decltype(ReporteGuardado::creado_ms), std::uint64_t>);
static_assert(std::is_same_v<decltype(ReporteGuardado::intentos), std::uint8_t>);
static_assert(std::is_same_v<decltype(ReporteGuardado::numero), std::uint32_t>);
static_assert(std::is_same_v<decltype(ReporteGuardado::ultimo_estado), ventrik::protocolo::EstadoDeReporte>);
static_assert(std::is_same_v<decltype(ReporteGuardado::cuerpo), std::vector<std::uint8_t>>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::armar_reportes_guardados),
                             std::vector<std::uint8_t> (*)(const std::vector<ReporteGuardado>&)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::leer_reportes_guardados),
                             std::optional<std::vector<ReporteGuardado>> (*)(gsl::span<const std::uint8_t>)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::agregar_reporte),
                             void (*)(std::vector<ReporteGuardado>&, ReporteGuardado)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::cargar_reportes),
                             std::vector<ReporteGuardado> (*)(const std::wstring&)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::guardar_reportes),
                             bool (*)(const std::wstring&, const std::vector<ReporteGuardado>&)>);

TEST_CASE("ReporteGuardadoTipos") {
  const ReporteGuardado nuevo;
  CHECK(nuevo.estado == EstadoLocalDeReporte::pendiente);
  CHECK(nuevo.secreto == std::array<std::uint8_t, ventrik::protocolo::kBytesSecretoDeReporte>{});
  CHECK(nuevo.creado_ms == 0);
  CHECK(nuevo.intentos == 0);
  CHECK(nuevo.numero == 0);
  CHECK(static_cast<int>(nuevo.ultimo_estado) == 0);
  CHECK(nuevo.cuerpo.empty());
  CHECK(ventrik::cliente::kMaximoArchivoReportes == 820207);
}
