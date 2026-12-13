#include <chrono>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "directory/consultas_directorio.h"
#include "directory/opciones_directorio.h"
#include "directory/registro_directorio.h"
#include <doctest/doctest.h>

namespace {
using namespace ventrik::directorio;

static_assert(static_cast<int>(Tarea::reporte) == static_cast<int>(Tarea::prueba) + 1, "reporte va despues de prueba");
static_assert(static_cast<int>(Tarea::estado) == static_cast<int>(Tarea::reporte) + 1, "estado va despues de reporte");
static_assert(static_cast<int>(EventoDirectorio::buzon_lleno) == static_cast<int>(EventoDirectorio::cerrando) + 1,
              "buzon_lleno va justo despues de cerrando");
static_assert(static_cast<int>(EventoDirectorio::buzon_lleno) < static_cast<int>(EventoDirectorio::cantidad),
              "buzon_lleno entra antes de cantidad");
static_assert(std::is_same<decltype(std::declval<ContextoDirectorio&>().buzon), Buzon*>::value, "el contexto lleva Buzon*");
static_assert(std::is_same<decltype(OpcionesDirectorio::reportes_por_ip), std::size_t>::value, "tipo de reportes_por_ip");
static_assert(std::is_same<decltype(OpcionesDirectorio::ventana_de_reportes), std::chrono::minutes>::value,
              "tipo de ventana_de_reportes");
}

TEST_CASE("OpcionesDelBuzonPorOmision") {
  const OpcionesDirectorio opciones;
  CHECK(opciones.reportes_por_ip == 5);
  CHECK(opciones.reportes_en_total == 60);
  CHECK(opciones.consultas_de_reportes_por_ip == 30);
  CHECK(opciones.consultas_de_reportes_en_total == 600);
  CHECK(opciones.ventana_de_reportes == std::chrono::minutes(60));
  CHECK(opciones.consultas_por_ip == 4);
  CHECK(opciones.listas_por_ip == 2);
}
