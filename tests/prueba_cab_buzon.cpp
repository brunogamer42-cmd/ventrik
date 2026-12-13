#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "directory/buzon.h"
#include <doctest/doctest.h>

namespace {
using namespace ventrik;
using namespace ventrik::directorio;

static_assert(kMaximoLineasEnCola == 16, "kMaximoLineasEnCola");
static_assert(kMaximoLargoDeOrden == 256, "kMaximoLargoDeOrden");
static_assert(kMaximoLineasDeLista == 50, "kMaximoLineasDeLista");
static_assert(kMaximoRangoDeOrden == 200, "kMaximoRangoDeOrden");
static_assert(kSegundosBuzonLleno == 3600, "kSegundosBuzonLleno");
static_assert(kReportesPorBloque48 == 10, "kReportesPorBloque48");

static_assert(std::is_same<Mostrar, std::function<void(std::string_view)>>::value, "Mostrar");
static_assert(std::is_constructible<Buzon, const OpcionesDirectorio&>::value, "Buzon se arma con las opciones");
static_assert(!std::is_default_constructible<Buzon>::value, "Buzon no se arma sin opciones");
static_assert(std::is_same<decltype(&Buzon::reportar),
                           std::optional<std::uint32_t> (Buzon::*)(const red::Direccion&, Instante)>::value,
              "Buzon::reportar");
static_assert(std::is_same<decltype(&Buzon::consultar),
                           std::optional<std::uint32_t> (Buzon::*)(const red::Direccion&, Instante)>::value,
              "Buzon::consultar");
static_assert(std::is_same<decltype(&Buzon::soltar_recibidos), std::size_t (Buzon::*)()>::value,
              "Buzon::soltar_recibidos");

static_assert(std::is_same<decltype(&mandar_reporte),
                           void (*)(ConsultaDirectorio&, const protocolo::Marco&, ContextoDirectorio&, Instante)>::value,
              "mandar_reporte");
static_assert(std::is_same<decltype(&consultar_reportes),
                           void (*)(ConsultaDirectorio&, const protocolo::Marco&, ContextoDirectorio&, Instante)>::value,
              "consultar_reportes");

static_assert(std::is_same<decltype(&leer_orden), OrdenDeConsola (*)(std::string_view, Idioma)>::value, "leer_orden");
static_assert(std::is_same<decltype(&ejecutar_orden),
                           void (*)(const OrdenDeConsola&, BaseDirectorio&, Idioma, std::uint64_t, const Mostrar&)>::value,
              "ejecutar_orden");
static_assert(std::is_same<decltype(&linea_de_lista), std::string (*)(const FilaDeReporte&, Idioma)>::value,
              "linea_de_lista");
static_assert(std::is_same<decltype(&mostrar_reporte), void (*)(const FilaDeReporte&, Idioma, const Mostrar&)>::value,
              "mostrar_reporte");

static_assert(std::is_constructible<ColaDeConsola, const red::Despertador&, Idioma>::value, "ColaDeConsola");
static_assert(std::is_same<decltype(&ColaDeConsola::poner), bool (ColaDeConsola::*)(std::string)>::value,
              "ColaDeConsola::poner");
static_assert(std::is_same<decltype(&ColaDeConsola::tomar), std::vector<std::string> (ColaDeConsola::*)()>::value,
              "ColaDeConsola::tomar");
static_assert(std::is_same<decltype(&ColaDeConsola::cerrar), void (ColaDeConsola::*)()>::value, "ColaDeConsola::cerrar");

static_assert(std::is_same<decltype(&atender_consola),
                           void (*)(ColaDeConsola&, Buzon&, BaseDirectorio*, const Mostrar&)>::value,
              "atender_consola");
static_assert(std::is_same<decltype(&empezar_consola),
                           std::shared_ptr<ColaDeConsola> (*)(const red::Despertador&, Idioma)>::value,
              "empezar_consola");
}

TEST_CASE("CabeceraBuzon") {
  const OrdenDeConsola orden;
  CHECK(orden.que == OrdenDeConsola::Que::desconocida);
  CHECK(orden.desde == 0);
  CHECK(orden.hasta == 0);
  CHECK(static_cast<int>(OrdenDeConsola::Que::lista) == 0);
  CHECK(static_cast<int>(OrdenDeConsola::Que::ver) == 1);
  CHECK(static_cast<int>(OrdenDeConsola::Que::resuelto) == 2);
  CHECK(static_cast<int>(OrdenDeConsola::Que::ayuda) == 3);
  CHECK(static_cast<int>(OrdenDeConsola::Que::desconocida) == 4);
  CHECK(kReportesPorBloque48 < OpcionesDirectorio{}.reportes_en_total);
  CHECK(kMaximoLineasEnCola < kMaximoLineasDeLista);
}
