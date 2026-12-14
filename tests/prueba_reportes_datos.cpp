#include <ostream>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <doctest/doctest.h>

#include "client/guardados.h"
#include "client/reportes.h"
#include "common/protocol/pedidos.h"
#include "common/red/red.h"
#include "common/texto.h"
#include "common/utf.h"
#include "common/version.h"

using ventrik::cliente::buzon_de_reportes;
using ventrik::cliente::datos_tecnicos;

TEST_CASE("DatosTecnicosDentroDeTopes") {
  const auto datos = datos_tecnicos("2026-11-30 14:05  Ventrik arranco.");
  CHECK(datos.version == ventrik::kVersionPrograma);
#if defined(VENTRIK_CLASICA)
  CHECK(datos.compilacion == ventrik::protocolo::Compilacion::clasica);
#else
  CHECK(datos.compilacion == ventrik::protocolo::Compilacion::moderna);
#endif
  for (const std::string* dato : {&datos.windows, &datos.procesador}) {
    CHECK_FALSE(dato->empty());
    CHECK(dato->size() <= ventrik::protocolo::kMaximoBytesDatoTecnico);
    CHECK(ventrik::es_utf8_valido(*dato));
    CHECK(ventrik::solo_caracteres_visibles(*dato));
  }
  CHECK(datos.windows.find(" bits") != std::string::npos);
  CHECK(datos.procesador.find("  ") == std::string::npos);
  CHECK(datos.memoria_mb > 0);
  CHECK(datos.memoria_mb <= ventrik::protocolo::kMaximoMemoriaMb);
  CHECK(datos.registro == "2026-11-30 14:05  Ventrik arranco.");
  CHECK(datos_tecnicos("").registro.empty());

  ventrik::protocolo::DirectorioMandarReporte reporte;
  reporte.texto = "prueba";
  reporte.datos = datos;
  ventrik::protocolo::Escritor escritor;
  escribir(escritor, reporte);
  CHECK(escritor.ok());
}

TEST_CASE("SinDirectoriosNoHayBuzon") {
  CHECK_FALSE(buzon_de_reportes(std::vector<ventrik::protocolo::RelayConocido>{}).has_value());
}

TEST_CASE("BuzonEsElPrimerDirectorioAgregado") {
  std::vector<ventrik::protocolo::RelayConocido> directorios(2);
  directorios[0].huella.fill(7);
  directorios[0].camino.direccion.puerto = 7702;
  directorios[1].huella.fill(8);
  const auto buzon = buzon_de_reportes(directorios);
  REQUIRE(buzon.has_value());
  CHECK(buzon->huella == directorios[0].huella);
  CHECK(buzon->camino.direccion.puerto == 7702);
}
