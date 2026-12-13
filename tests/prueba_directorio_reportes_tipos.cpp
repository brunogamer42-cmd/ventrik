#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include <gsl/gsl>

#include "common/protocol/directorio.h"
#include "common/protocol/directorio_reportes.h"
#include "directory/base_directorio.h"
#include <doctest/doctest.h>

namespace {
using namespace ventrik;
using namespace ventrik::directorio;

static_assert(std::is_same<SecretoDeReporte, std::array<std::uint8_t, protocolo::kBytesSecretoDeReporte>>::value,
              "SecretoDeReporte es un arreglo de kBytesSecretoDeReporte");
static_assert(std::is_same<decltype(&BaseDirectorio::buscar_reporte),
                           std::optional<std::uint32_t> (BaseDirectorio::*)(const SecretoDeReporte&)>::value,
              "buscar_reporte");
static_assert(std::is_same<decltype(&BaseDirectorio::guardar_reporte),
                           ResultadoDeGuardar (BaseDirectorio::*)(const ReporteDelBuzon&)>::value,
              "guardar_reporte");
static_assert(std::is_same<decltype(&BaseDirectorio::estados_de_reportes),
                           std::vector<protocolo::EstadoDeUnReporte> (BaseDirectorio::*)(
                               gsl::span<const SecretoDeReporte>)>::value,
              "estados_de_reportes");
static_assert(std::is_same<decltype(&BaseDirectorio::reportes_abiertos), std::size_t (BaseDirectorio::*)()>::value,
              "reportes_abiertos");
static_assert(std::is_same<decltype(&BaseDirectorio::ultimos_abiertos),
                           std::vector<FilaDeReporte> (BaseDirectorio::*)(std::size_t)>::value,
              "ultimos_abiertos");
static_assert(std::is_same<decltype(&BaseDirectorio::reporte),
                           std::optional<FilaDeReporte> (BaseDirectorio::*)(std::uint32_t)>::value,
              "reporte");
static_assert(std::is_same<decltype(&BaseDirectorio::marcar_reportes),
                           std::size_t (BaseDirectorio::*)(std::uint32_t, std::uint32_t, protocolo::EstadoDeReporte,
                                                           std::uint64_t)>::value,
              "marcar_reportes");
}

TEST_CASE("TiposDeReportesDeLaBase") {
  const ReporteDelBuzon reporte;
  CHECK(reporte.secreto == SecretoDeReporte{});
  CHECK(reporte.tipo == 0);
  CHECK(reporte.version.empty());
  CHECK(reporte.compilacion == 0);
  CHECK_FALSE(reporte.cierre);
  CHECK(reporte.recibido == 0);
  CHECK(reporte.texto.empty());
  CHECK(reporte.tecnicos.empty());
  CHECK(reporte.contacto.empty());
  CHECK(reporte.tamano == 0);

  const FilaDeReporte fila;
  CHECK(fila.numero == 0);
  CHECK(fila.estado == 0);
  CHECK(fila.cambiado == 0);
  CHECK_FALSE(fila.danada);

  const ResultadoDeGuardar resultado;
  CHECK(resultado.como == AlGuardar::fallo);
  CHECK(resultado.numero == 0);

  CHECK(static_cast<int>(AlGuardar::guardado) == 0);
  CHECK(static_cast<int>(AlGuardar::ya_estaba) == 1);
  CHECK(static_cast<int>(AlGuardar::lleno) == 2);
  CHECK(static_cast<int>(AlGuardar::fallo) == 3);
  CHECK(kMaximoReportes == 10000);
  CHECK(kMaximoBytesDeReportes == 52428800);
}
