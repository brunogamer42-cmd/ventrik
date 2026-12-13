#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <windows.h>

#include <gsl/gsl>
#include <sqlite3.h>

#include "common/protocol/directorio.h"
#include "common/utf.h"
#include "directory/base_directorio.h"
#include "server/consulta.h"
#include <doctest/doctest.h>

using ventrik::directorio::AlGuardar;
using ventrik::directorio::BaseDirectorio;
using ventrik::directorio::ReporteDelBuzon;
using ventrik::directorio::SecretoDeReporte;
using ventrik::servidor::Consulta;
using ventrik::servidor::ejecutar;

namespace {
constexpr std::uint64_t kHora = 3600000;

std::wstring archivo_de_prueba(const wchar_t* nombre) {
  std::array<wchar_t, MAX_PATH> carpeta{};
  REQUIRE(GetTempPathW(static_cast<DWORD>(carpeta.size()), carpeta.data()) > 0);
  return std::wstring(carpeta.data()) + L"ventrik_reportes_guardar_" + std::to_wstring(GetCurrentProcessId()) + L"_" +
         nombre + L".db";
}

void borrar_base_de_prueba(const std::wstring& archivo) {
  for (const auto* final : {L"", L"-wal", L"-shm", L"-journal"}) {
    DeleteFileW((archivo + final).c_str());
  }
}

void correr_sql(const std::wstring& archivo, const char* sql) {
  sqlite3* base = nullptr;
  REQUIRE(sqlite3_open_v2(ventrik::a_utf8(archivo).c_str(), &base, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE,
                          nullptr) == SQLITE_OK);
  const auto cerrar = gsl::finally([base] { sqlite3_close(base); });
  REQUIRE(ejecutar(base, sql));
}

std::int64_t numero(const std::wstring& archivo, const char* sql) {
  sqlite3* base = nullptr;
  REQUIRE(sqlite3_open_v2(ventrik::a_utf8(archivo).c_str(), &base, SQLITE_OPEN_READWRITE, nullptr) == SQLITE_OK);
  const auto cerrar = gsl::finally([base] { sqlite3_close(base); });
  Consulta consulta(base, sql);
  REQUIRE(consulta.paso() == SQLITE_ROW);
  return consulta.columna_entero(0);
}

SecretoDeReporte secreto(std::uint8_t relleno) {
  SecretoDeReporte valor{};
  valor.fill(relleno);
  return valor;
}

ReporteDelBuzon reporte(std::uint8_t relleno, std::uint64_t recibido = 7200000, std::uint64_t tamano = 100) {
  ReporteDelBuzon nuevo;
  nuevo.secreto = secreto(relleno);
  nuevo.tipo = 1;
  nuevo.version = "0.7.5";
  nuevo.compilacion = 1;
  nuevo.recibido = recibido;
  nuevo.texto = "algo anda mal";
  nuevo.tamano = tamano;
  return nuevo;
}

void llenar_con_resueltos(const std::wstring& archivo, int cantidad, int estado, std::uint64_t tamano) {
  const std::string sql =
      "INSERT INTO reportes(secreto, tipo, version, compilacion, cierre, estado, recibido, cambiado, texto, tamano) "
      "SELECT randomblob(32), 1, '', 1, 0, " + std::to_string(estado) + ", 0, 0, 'x', " + std::to_string(tamano) +
      " FROM (WITH RECURSIVE c(n) AS (SELECT 1 UNION ALL SELECT n + 1 FROM c WHERE n < " + std::to_string(cantidad) +
      ") SELECT n FROM c)";
  correr_sql(archivo, sql.c_str());
}
}

TEST_CASE("GuardarYBuscarReporte") {
  const std::wstring archivo = archivo_de_prueba(L"guardar");
  borrar_base_de_prueba(archivo);
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    CHECK_FALSE(base->buscar_reporte(secreto(1)).has_value());
    const auto primero = base->guardar_reporte(reporte(1));
    CHECK(primero.como == AlGuardar::guardado);
    CHECK(primero.numero == 1);
    const auto segundo = base->guardar_reporte(reporte(2));
    CHECK(segundo.como == AlGuardar::guardado);
    CHECK(segundo.numero == 2);
    REQUIRE(base->buscar_reporte(secreto(1)).has_value());
    CHECK(*base->buscar_reporte(secreto(1)) == 1);
    CHECK(*base->buscar_reporte(secreto(2)) == 2);
    CHECK_FALSE(base->buscar_reporte(secreto(3)).has_value());
  }
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes") == 2);
  CHECK(numero(archivo, "SELECT estado FROM reportes WHERE numero = 1") == 1);
  CHECK(numero(archivo, "SELECT recibido FROM reportes WHERE numero = 1") == 7200000);
  CHECK(numero(archivo, "SELECT tamano FROM reportes WHERE numero = 1") == 100);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes WHERE version = '0.7.5' AND compilacion = 1 AND cierre = 0") == 2);
  borrar_base_de_prueba(archivo);
}

TEST_CASE("ReporteRepetidoDevuelveElMismoNumero") {
  const std::wstring archivo = archivo_de_prueba(L"repetido");
  borrar_base_de_prueba(archivo);
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    const auto primero = base->guardar_reporte(reporte(1));
    REQUIRE(primero.como == AlGuardar::guardado);
    const auto otra_vez = base->guardar_reporte(reporte(1, 10800000));
    CHECK(otra_vez.como == AlGuardar::ya_estaba);
    CHECK(otra_vez.numero == primero.numero);
    const auto nuevo = base->guardar_reporte(reporte(2));
    CHECK(nuevo.como == AlGuardar::guardado);
    CHECK(nuevo.numero == primero.numero + 1);
  }
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes") == 2);
  CHECK(numero(archivo, "SELECT recibido FROM reportes WHERE numero = 1") == 7200000);
  borrar_base_de_prueba(archivo);
}

TEST_CASE("LlenoBorraResueltosViejos") {
  const std::wstring archivo = archivo_de_prueba(L"lleno_resueltos");
  borrar_base_de_prueba(archivo);
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
  }
  llenar_con_resueltos(archivo, 10000, 3, 1);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes") == 10000);
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    const auto nuevo = base->guardar_reporte(reporte(9));
    CHECK(nuevo.como == AlGuardar::guardado);
    CHECK(nuevo.numero == 10001);
  }
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes") == 10000);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes WHERE numero = 1") == 0);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes WHERE numero = 2") == 1);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes WHERE estado = 1") == 1);
  borrar_base_de_prueba(archivo);
}

TEST_CASE("LlenoSinResueltosNoGuarda") {
  const std::wstring archivo = archivo_de_prueba(L"lleno_sin_resueltos");
  borrar_base_de_prueba(archivo);
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
  }
  llenar_con_resueltos(archivo, 10000, 1, 1);
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    const auto nuevo = base->guardar_reporte(reporte(9));
    CHECK(nuevo.como == AlGuardar::lleno);
    CHECK(nuevo.numero == 0);
    CHECK_FALSE(base->buscar_reporte(secreto(9)).has_value());
  }
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes") == 10000);
  borrar_base_de_prueba(archivo);
}

TEST_CASE("LlenoPorBytesBorraResueltos") {
  const std::wstring archivo = archivo_de_prueba(L"lleno_bytes");
  borrar_base_de_prueba(archivo);
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
  }
  SUBCASE("el resuelto alcanza") {
    correr_sql(archivo,
               "INSERT INTO reportes(secreto, tipo, version, compilacion, cierre, estado, recibido, cambiado, texto, tamano) "
               "VALUES(randomblob(32), 1, '', 1, 0, 3, 0, 0, 'x', 31457280), "
               "(randomblob(32), 1, '', 1, 0, 1, 0, 0, 'x', 20971520)");
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    const auto nuevo = base->guardar_reporte(reporte(9, 7200000, 5242880));
    CHECK(nuevo.como == AlGuardar::guardado);
    base.reset();
    CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes") == 2);
    CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes WHERE estado = 3") == 0);
  }
  SUBCASE("el resuelto no alcanza y vuelve") {
    correr_sql(archivo,
               "INSERT INTO reportes(secreto, tipo, version, compilacion, cierre, estado, recibido, cambiado, texto, tamano) "
               "VALUES(randomblob(32), 1, '', 1, 0, 3, 0, 0, 'x', 10485760), "
               "(randomblob(32), 1, '', 1, 0, 1, 0, 0, 'x', 41943040)");
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    const auto nuevo = base->guardar_reporte(reporte(9, 7200000, 15728640));
    CHECK(nuevo.como == AlGuardar::lleno);
    base.reset();
    CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes") == 2);
    CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes WHERE estado = 3") == 1);
  }
  borrar_base_de_prueba(archivo);
}

TEST_CASE("EstadosSoloDeLosSecretosPedidos") {
  const std::wstring archivo = archivo_de_prueba(L"estados");
  borrar_base_de_prueba(archivo);
  auto base = BaseDirectorio::abrir(archivo);
  REQUIRE(base);
  REQUIRE(base->guardar_reporte(reporte(1)).numero == 1);
  REQUIRE(base->guardar_reporte(reporte(2)).numero == 2);
  REQUIRE(base->guardar_reporte(reporte(3)).numero == 3);
  correr_sql(archivo, "UPDATE reportes SET estado = 3 WHERE numero = 1");
  correr_sql(archivo, "UPDATE reportes SET estado = 9 WHERE numero = 3");
  const std::vector<SecretoDeReporte> pedidos{secreto(2), secreto(77), secreto(1), secreto(3)};
  const auto estados = base->estados_de_reportes(pedidos);
  REQUIRE(estados.size() == 3);
  CHECK(estados[0].numero == 2);
  CHECK(estados[0].estado == ventrik::protocolo::EstadoDeReporte::nuevo);
  CHECK(estados[0].tipo == 1);
  CHECK(estados[1].numero == 1);
  CHECK(estados[1].estado == ventrik::protocolo::EstadoDeReporte::resuelto);
  CHECK(estados[2].numero == 3);
  CHECK(estados[2].estado == ventrik::protocolo::EstadoDeReporte::desconocido);
  CHECK(base->estados_de_reportes(std::vector<SecretoDeReporte>{secreto(77)}).empty());
  CHECK(base->estados_de_reportes(std::vector<SecretoDeReporte>{}).empty());
  base.reset();
  borrar_base_de_prueba(archivo);
}

TEST_CASE("NumerosNoSeRepitenTrasBorrar") {
  const std::wstring archivo = archivo_de_prueba(L"numeros");
  borrar_base_de_prueba(archivo);
  auto base = BaseDirectorio::abrir(archivo);
  REQUIRE(base);
  REQUIRE(base->guardar_reporte(reporte(1)).numero == 1);
  REQUIRE(base->guardar_reporte(reporte(2)).numero == 2);
  correr_sql(archivo, "DELETE FROM reportes WHERE numero = 2");
  const auto nuevo = base->guardar_reporte(reporte(3));
  CHECK(nuevo.como == AlGuardar::guardado);
  CHECK(nuevo.numero == 3);
  base.reset();
  borrar_base_de_prueba(archivo);
}

TEST_CASE("SinDatosTecnicosQuedaNulo") {
  const std::wstring archivo = archivo_de_prueba(L"nulos");
  borrar_base_de_prueba(archivo);
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    REQUIRE(base->guardar_reporte(reporte(1)).como == AlGuardar::guardado);
    ReporteDelBuzon completo = reporte(2);
    completo.tecnicos = "Windows 10\nCPU\n8192\nregistro";
    completo.contacto = "yo@example.com";
    REQUIRE(base->guardar_reporte(completo).como == AlGuardar::guardado);
  }
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes WHERE numero = 1 AND tecnicos IS NULL AND contacto IS NULL") == 1);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes WHERE numero = 2 AND tecnicos IS NOT NULL AND contacto IS NOT NULL") == 1);
  CHECK(numero(archivo,
               "SELECT COUNT(*) FROM reportes WHERE numero = 2 AND CAST(contacto AS TEXT) = 'yo@example.com' "
               "AND CAST(tecnicos AS TEXT) = 'Windows 10' || char(10) || 'CPU' || char(10) || '8192' || char(10) || 'registro'") == 1);
  borrar_base_de_prueba(archivo);
}

TEST_CASE("CambiadoNoGuardaLaHoraExacta") {
  const std::wstring archivo = archivo_de_prueba(L"hora");
  borrar_base_de_prueba(archivo);
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    REQUIRE(base->guardar_reporte(reporte(1, 2 * kHora)).como == AlGuardar::guardado);
  }
  CHECK(numero(archivo, "SELECT cambiado FROM reportes WHERE numero = 1") == 7200000);
  CHECK(numero(archivo, "SELECT cambiado % 3600000 FROM reportes WHERE numero = 1") == 0);
  CHECK(numero(archivo, "SELECT cambiado - recibido FROM reportes WHERE numero = 1") == 0);
  CHECK(numero(archivo, "SELECT recibido % 3600000 FROM reportes WHERE numero = 1") == 0);
  borrar_base_de_prueba(archivo);
}
