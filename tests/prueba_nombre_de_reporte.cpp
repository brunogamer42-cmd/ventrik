#include <cstdint>
#include <string>

#include "common/protocol/directorio_reportes.h"
#include <doctest/doctest.h>

using ventrik::protocolo::nombre_de_reporte;

TEST_CASE("NombreDeReporteConCuatroCifras") {
  CHECK(nombre_de_reporte(0) == "R-0000");
  CHECK(nombre_de_reporte(1) == "R-0001");
  CHECK(nombre_de_reporte(42) == "R-0042");
  CHECK(nombre_de_reporte(142) == "R-0142");
  CHECK(nombre_de_reporte(9999) == "R-9999");
  CHECK(nombre_de_reporte(10000) == "R-10000");
  CHECK(nombre_de_reporte(4294967295u) == "R-4294967295");
}
