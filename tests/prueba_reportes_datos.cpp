#include <ostream>
#include <cstdint>
#include <optional>
#include <string>

#include <doctest/doctest.h>

#include "client/guardados.h"
#include "client/reportes.h"
#include "common/protocol/lista_del_servidor.h"
#include "common/protocol/pedidos.h"
#include "common/red/red.h"
#include "common/texto.h"
#include "common/utf.h"
#include "common/version.h"

using ventrik::cliente::buzon_de_reportes;
using ventrik::cliente::datos_tecnicos;
using ventrik::protocolo::directorio_oficial;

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

TEST_CASE("SinOficialNoHayBuzon") {
  if (directorio_oficial().has_value()) {
    return;
  }
  CHECK_FALSE(buzon_de_reportes(false).has_value());
  CHECK_FALSE(buzon_de_reportes(true).has_value());
}

TEST_CASE("BuzonLocalUsaLaHuellaOficial") {
  const auto oficial = directorio_oficial();
  if (!oficial.has_value()) {
    return;
  }
  const auto remoto = buzon_de_reportes(false);
  REQUIRE(remoto.has_value());
  CHECK(remoto->huella == oficial->huella);
  CHECK(remoto->nombre == oficial->nombre);
  CHECK(remoto->camino.tipo == oficial->camino.tipo);
  CHECK(remoto->camino.nombre == oficial->camino.nombre);
  CHECK(remoto->camino.direccion.puerto == oficial->camino.direccion.puerto);

  const auto local = buzon_de_reportes(true);
  REQUIRE(local.has_value());
  CHECK(local->huella == oficial->huella);
  CHECK(local->nombre == oficial->nombre);
  CHECK(local->camino.tipo == ventrik::protocolo::TipoDeCamino::ipv4);
  CHECK(local->camino.direccion.ipv4 == 0x7F000001u);
  CHECK(local->camino.direccion.puerto == ventrik::red::kPuertoDirectorio);
  CHECK(local->camino.nombre.empty());
}

TEST_CASE("OficialApagadoIgualTieneBuzon") {
  const auto oficial = directorio_oficial();
  ventrik::cliente::Guardados apagado;
  apagado.ajustes[static_cast<std::uint16_t>(ventrik::cliente::Ajuste::directorio_oficial)] = {0};
  REQUIRE(apagado.ajustes.size() == 1);
  CHECK(buzon_de_reportes(false).has_value() == oficial.has_value());
  CHECK(buzon_de_reportes(true).has_value() == oficial.has_value());
  if (!oficial.has_value()) {
    return;
  }
  CHECK(buzon_de_reportes(false)->huella == oficial->huella);
  CHECK(buzon_de_reportes(false)->camino.direccion.puerto == oficial->camino.direccion.puerto);
  CHECK(buzon_de_reportes(true)->huella == oficial->huella);
}
