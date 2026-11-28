#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include "common/protocol/directorio_reportes.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;

static_assert(DirectorioMandarReporte::kTipo == TipoMensaje::directorio_mandar_reporte, "118");
static_assert(DirectorioReporteRecibido::kTipo == TipoMensaje::directorio_reporte_recibido, "119");
static_assert(DirectorioConsultarReportes::kTipo == TipoMensaje::directorio_consultar_reportes, "120");
static_assert(DirectorioEstadoDeReportes::kTipo == TipoMensaje::directorio_estado_de_reportes, "121");
static_assert(std::is_same_v<decltype(DirectorioMandarReporte::secreto),
                             std::array<std::uint8_t, kBytesSecretoDeReporte>>);
static_assert(std::is_same_v<decltype(DirectorioMandarReporte::datos), std::optional<DatosTecnicos>>);
static_assert(std::is_same_v<decltype(DirectorioConsultarReportes::secretos),
                             std::vector<std::array<std::uint8_t, kBytesSecretoDeReporte>>>);
static_assert(std::is_same_v<decltype(EstadoDeUnReporte::tipo), std::uint8_t>);

TEST_CASE("DirectorioCabReportesValoresDeFabrica") {
  const DatosTecnicos datos;
  CHECK(datos.version == ventrik::VersionPrograma{});
  CHECK(datos.compilacion == Compilacion::moderna);
  CHECK(datos.windows.empty());
  CHECK(datos.procesador.empty());
  CHECK(datos.memoria_mb == 0);
  CHECK(datos.registro.empty());
  const DirectorioMandarReporte reporte;
  CHECK(reporte.prueba_de_trabajo == 0);
  CHECK(reporte.tipo == TipoDeReporte::algo_anda_mal);
  CHECK_FALSE(reporte.despues_de_un_cierre);
  CHECK(reporte.texto.empty());
  CHECK_FALSE(reporte.datos.has_value());
  CHECK(reporte.contacto.empty());
  for (const std::uint8_t byte : reporte.secreto) {
    CHECK(byte == 0);
  }
  const DirectorioReporteRecibido recibido;
  CHECK(recibido.numero == 0);
  const DirectorioConsultarReportes consulta;
  CHECK(consulta.secretos.empty());
  const EstadoDeUnReporte uno;
  CHECK(uno.numero == 0);
  CHECK(uno.tipo == 0);
  CHECK(uno.estado == EstadoDeReporte::desconocido);
  const DirectorioEstadoDeReportes estado;
  CHECK(estado.reportes.empty());
}
