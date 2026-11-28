#include <array>
#include <cstdint>
#include <memory>
#include <string>

#include <windows.h>

#include <gsl/gsl>
#include <sqlite3.h>

#include "common/utf.h"
#include "directory/base_directorio.h"
#include "server/consulta.h"
#include <doctest/doctest.h>

using ventrik::directorio::BaseDirectorio;
using ventrik::servidor::Consulta;
using ventrik::servidor::ejecutar;

namespace {
std::wstring archivo_de_prueba(const wchar_t* nombre) {
  std::array<wchar_t, MAX_PATH> carpeta{};
  REQUIRE(GetTempPathW(static_cast<DWORD>(carpeta.size()), carpeta.data()) > 0);
  return std::wstring(carpeta.data()) + L"ventrik_base_directorio_" + std::to_wstring(GetCurrentProcessId()) + L"_" +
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

const char kTablasYIndices[] =
    "SELECT COUNT(*) FROM sqlite_master WHERE name IN ('reportes', 'nombres', 'reportes_por_estado', 'nombres_por_visto')";
}

TEST_CASE("BaseDirectorioNuevaEnVersion1") {
  const std::wstring archivo = archivo_de_prueba(L"nueva");
  borrar_base_de_prueba(archivo);
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    CHECK(base->version() == 1);
    CHECK(base->version() == ventrik::directorio::kVersionBaseDirectorio);
  }
  CHECK(numero(archivo, "PRAGMA user_version") == 1);
  CHECK(numero(archivo, kTablasYIndices) == 4);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM sqlite_master WHERE type IN ('trigger', 'view')") == 0);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM pragma_index_list('reportes') WHERE \"unique\" = 1") == 1);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM pragma_table_info('nombres')") == 4);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes") == 0);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM nombres") == 0);
  borrar_base_de_prueba(archivo);
  auto en_memoria = BaseDirectorio::abrir(L"");
  REQUIRE(en_memoria);
  CHECK(en_memoria->version() == 1);
}

TEST_CASE("BaseDirectorioFuturaNoAbre") {
  const std::wstring archivo = archivo_de_prueba(L"futura");
  borrar_base_de_prueba(archivo);
  correr_sql(archivo, "PRAGMA user_version=2;");
  CHECK_FALSE(BaseDirectorio::abrir(archivo));
  CHECK(numero(archivo, "PRAGMA user_version") == 2);
  CHECK(numero(archivo, kTablasYIndices) == 0);
  correr_sql(archivo, "PRAGMA user_version=1;");
  CHECK(BaseDirectorio::abrir(archivo));
  CHECK(numero(archivo, kTablasYIndices) == 4);
  borrar_base_de_prueba(archivo);
}

TEST_CASE("BaseDirectorioReportesSinIp") {
  const std::wstring archivo = archivo_de_prueba(L"sin_ip");
  borrar_base_de_prueba(archivo);
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
  }
  CHECK(numero(archivo, "SELECT COUNT(*) FROM pragma_table_info('reportes')") == 13);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM pragma_table_info('reportes') WHERE name IN ('numero', 'secreto', 'tipo',"
                        " 'version', 'compilacion', 'cierre', 'estado', 'recibido', 'cambiado', 'texto', 'tecnicos',"
                        " 'contacto', 'tamano')") == 13);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM pragma_table_info('nombres')") == 4);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM pragma_table_info('nombres') WHERE name IN ('forma', 'nombre',"
                        " 'huella', 'visto')") == 4);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM pragma_table_info('reportes') WHERE name LIKE 'ip%' OR name LIKE '%\\_ip%'"
                        " ESCAPE '\\' OR name LIKE '%direccion%' OR name LIKE '%origen%'") == 0);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM pragma_table_info('nombres') WHERE name LIKE 'ip%' OR name LIKE '%\\_ip%'"
                        " ESCAPE '\\' OR name LIKE '%direccion%' OR name LIKE '%origen%'") == 0);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM pragma_table_info('reportes') WHERE name = 'estado' AND dflt_value = '1'") == 1);
  borrar_base_de_prueba(archivo);
}

TEST_CASE("BaseDirectorioReabreIgual") {
  const std::wstring archivo = archivo_de_prueba(L"reabre");
  borrar_base_de_prueba(archivo);
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
  }
  correr_sql(archivo, "INSERT INTO nombres(forma, nombre, huella, visto) VALUES ('ana', 'Ana', x'01', 5);");
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    CHECK(base->version() == 1);
  }
  CHECK(numero(archivo, "PRAGMA user_version") == 1);
  CHECK(numero(archivo, kTablasYIndices) == 4);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM nombres") == 1);
  {
    auto primera = BaseDirectorio::abrir(archivo);
    REQUIRE(primera);
    CHECK(primera->version() == 1);
  }
  CHECK(numero(archivo, "SELECT visto FROM nombres WHERE forma = 'ana'") == 5);
  borrar_base_de_prueba(archivo);
}
