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
  return std::wstring(carpeta.data()) + L"ventrik_base_indice_" + std::to_wstring(GetCurrentProcessId()) + L"_" +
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

const char kIndiceDeHuella[] =
    "SELECT COUNT(*) FROM pragma_index_list('nombres') WHERE name = 'nombres_por_huella'";
const char kColumnaDelIndice[] =
    "SELECT COUNT(*) FROM pragma_index_info('nombres_por_huella') WHERE name = 'huella'";
}

TEST_CASE("BaseTieneIndicePorHuella") {
  const std::wstring archivo = archivo_de_prueba(L"nueva");
  borrar_base_de_prueba(archivo);
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    CHECK(base->version() == 1);
  }
  CHECK(numero(archivo, kIndiceDeHuella) == 1);
  CHECK(numero(archivo, kColumnaDelIndice) == 1);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM pragma_index_list('nombres') WHERE name = 'nombres_por_visto'") == 1);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM pragma_table_info('nombres')") == 4);
  borrar_base_de_prueba(archivo);

  const std::wstring vieja = archivo_de_prueba(L"vieja");
  borrar_base_de_prueba(vieja);
  correr_sql(vieja,
             "CREATE TABLE nombres(forma TEXT PRIMARY KEY, nombre TEXT NOT NULL, huella BLOB NOT NULL,\n"
             "  visto INTEGER NOT NULL);\n"
             "CREATE INDEX nombres_por_visto ON nombres(visto);\n"
             "INSERT INTO nombres VALUES('forma', 'Nombre', x'01', 5);\n"
             "PRAGMA user_version=1;");
  CHECK(numero(vieja, kIndiceDeHuella) == 0);
  {
    auto base = BaseDirectorio::abrir(vieja);
    REQUIRE(base);
    CHECK(base->version() == 1);
  }
  CHECK(numero(vieja, kIndiceDeHuella) == 1);
  CHECK(numero(vieja, kColumnaDelIndice) == 1);
  CHECK(numero(vieja, "SELECT COUNT(*) FROM nombres") == 1);
  {
    auto base = BaseDirectorio::abrir(vieja);
    REQUIRE(base);
  }
  CHECK(numero(vieja, kIndiceDeHuella) == 1);
  borrar_base_de_prueba(vieja);
}
