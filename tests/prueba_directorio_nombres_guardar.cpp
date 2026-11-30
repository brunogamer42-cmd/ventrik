#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <windows.h>

#include <gsl/gsl>
#include <sqlite3.h>

#include "common/plegado.h"
#include "common/utf.h"
#include "directory/base_directorio.h"
#include "server/consulta.h"
#include <doctest/doctest.h>

using ventrik::a_utf8;
using ventrik::plegar;
using ventrik::directorio::BaseDirectorio;
using ventrik::directorio::kMaximoNombresConocidos;
using ventrik::directorio::kMsNombreConocido;
using ventrik::directorio::NombreConocido;
using ventrik::servidor::Consulta;
using ventrik::servidor::ejecutar;

namespace {
constexpr std::uint64_t kAhora = 10 * kMsNombreConocido;
constexpr std::uint64_t kUnDia = 86400000;

std::wstring archivo_de_prueba(const wchar_t* nombre) {
  std::array<wchar_t, MAX_PATH> carpeta{};
  REQUIRE(GetTempPathW(static_cast<DWORD>(carpeta.size()), carpeta.data()) > 0);
  return std::wstring(carpeta.data()) + L"ventrik_nombres_guardar_" + std::to_wstring(GetCurrentProcessId()) + L"_" +
         nombre + L".db";
}

void borrar_base_de_prueba(const std::wstring& archivo) {
  for (const auto* final : {L"", L"-wal", L"-shm", L"-journal"}) {
    DeleteFileW((archivo + final).c_str());
  }
}

void correr_sql(const std::wstring& archivo, const char* sql) {
  sqlite3* base = nullptr;
  REQUIRE(sqlite3_open_v2(a_utf8(archivo).c_str(), &base, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) ==
          SQLITE_OK);
  const auto cerrar = gsl::finally([base] { sqlite3_close(base); });
  REQUIRE(ejecutar(base, sql));
}

std::int64_t numero(const std::wstring& archivo, const std::string& sql) {
  sqlite3* base = nullptr;
  REQUIRE(sqlite3_open_v2(a_utf8(archivo).c_str(), &base, SQLITE_OPEN_READWRITE, nullptr) == SQLITE_OK);
  const auto cerrar = gsl::finally([base] { sqlite3_close(base); });
  Consulta consulta(base, sql.c_str());
  REQUIRE(consulta.paso() == SQLITE_ROW);
  return consulta.columna_entero(0);
}

std::string texto(const std::wstring& archivo, const std::string& sql) {
  sqlite3* base = nullptr;
  REQUIRE(sqlite3_open_v2(a_utf8(archivo).c_str(), &base, SQLITE_OPEN_READWRITE, nullptr) == SQLITE_OK);
  const auto cerrar = gsl::finally([base] { sqlite3_close(base); });
  Consulta consulta(base, sql.c_str());
  REQUIRE(consulta.paso() == SQLITE_ROW);
  return consulta.columna_texto(0);
}

ventrik::cifrado::Huella::Bytes huella(std::uint8_t marca) {
  ventrik::cifrado::Huella::Bytes bytes{};
  bytes[0] = marca;
  return bytes;
}

std::string forma_de(const std::string& nombre) { return a_utf8(plegar(nombre).forma_de_letras); }

std::string hex_de(std::uint8_t marca) {
  static const char cifras[] = "0123456789ABCDEF";
  std::string hex = {cifras[marca >> 4], cifras[marca & 15]};
  hex.append(62, '0');
  return hex;
}

std::string filas_de(const std::string& nombre, std::uint8_t marca) {
  return "SELECT COUNT(*) FROM nombres WHERE forma='" + forma_de(nombre) + "' AND huella=x'" + hex_de(marca) + "'";
}

const char kTodas[] = "SELECT COUNT(*) FROM nombres";
}

TEST_CASE("NombreLibreSeAnota") {
  const std::wstring archivo = archivo_de_prueba(L"libre");
  borrar_base_de_prueba(archivo);
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    const std::vector<NombreConocido> nombres{{"Escuadron", huella(1)}};
    CHECK(base->anotar_nombres(nombres, kAhora));
  }
  CHECK(numero(archivo, kTodas) == 1);
  CHECK(numero(archivo, filas_de("Escuadron", 1)) == 1);
  CHECK(texto(archivo, "SELECT nombre FROM nombres") == "Escuadron");
  CHECK(numero(archivo, "SELECT visto FROM nombres") == static_cast<std::int64_t>(kAhora));
  CHECK(texto(archivo, "SELECT forma FROM nombres") == forma_de("Escuadron"));

  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    const std::vector<NombreConocido> mismo{{"Escuadron", huella(1)}};
    CHECK(base->anotar_nombres(mismo, kAhora + 5000));
  }
  CHECK(numero(archivo, kTodas) == 1);
  CHECK(numero(archivo, "SELECT visto FROM nombres") == static_cast<std::int64_t>(kAhora + 5000));
  borrar_base_de_prueba(archivo);
}

TEST_CASE("UnaFilaPorHuella") {
  const std::wstring archivo = archivo_de_prueba(L"unafila");
  borrar_base_de_prueba(archivo);
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    CHECK(base->anotar_nombres(std::vector<NombreConocido>{{"Alfa", huella(1)}}, kAhora));
    CHECK(base->anotar_nombres(std::vector<NombreConocido>{{"Beta", huella(1)}}, kAhora + 1));
    CHECK(base->anotar_nombres(std::vector<NombreConocido>{{"Gamma", huella(2)}}, kAhora + 2));
    CHECK(base->anotar_nombres(std::vector<NombreConocido>{{"Delta", huella(3)}, {"Epsilon", huella(3)}}, kAhora + 3));
  }
  CHECK(numero(archivo, kTodas) == 3);
  CHECK(numero(archivo, filas_de("Alfa", 1)) == 0);
  CHECK(numero(archivo, filas_de("Beta", 1)) == 1);
  CHECK(numero(archivo, filas_de("Gamma", 2)) == 1);
  CHECK(numero(archivo, filas_de("Delta", 3)) == 0);
  CHECK(numero(archivo, filas_de("Epsilon", 3)) == 1);
  borrar_base_de_prueba(archivo);
}

TEST_CASE("TablaLlenaNoBorraNombresRecientes") {
  const std::wstring archivo = archivo_de_prueba(L"llena");
  borrar_base_de_prueba(archivo);
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
  }
  correr_sql(archivo,
             ("WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM n WHERE i<" +
              std::to_string(kMaximoNombresConocidos) +
              ") INSERT INTO nombres SELECT 'RELLENO'||i, 'Relleno'||i, zeroblob(32), " +
              std::to_string(kAhora - 1000) + " FROM n;")
                 .c_str());
  CHECK(numero(archivo, kTodas) == static_cast<std::int64_t>(kMaximoNombresConocidos));
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    CHECK_FALSE(base->anotar_nombres(std::vector<NombreConocido>{{"Escuadron", huella(1)}}, kAhora));
  }
  CHECK(numero(archivo, kTodas) == static_cast<std::int64_t>(kMaximoNombresConocidos));
  CHECK(numero(archivo, filas_de("Escuadron", 1)) == 0);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM nombres WHERE forma='RELLENO1'") == 1);
  borrar_base_de_prueba(archivo);
}

TEST_CASE("NombreViejoDeTreintaDiasSeBorra") {
  const std::wstring archivo = archivo_de_prueba(L"viejo");
  borrar_base_de_prueba(archivo);
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    CHECK(base->anotar_nombres(std::vector<NombreConocido>{{"Viejo", huella(1)}}, kAhora));
    CHECK(base->anotar_nombres(std::vector<NombreConocido>{{"Reciente", huella(2)}}, kAhora + kUnDia));
    CHECK(base->borrar_nombres_viejos(kAhora + kUnDia) == 0);
    CHECK(base->borrar_nombres_viejos(kAhora + kMsNombreConocido + 1) == 1);
  }
  CHECK(numero(archivo, kTodas) == 1);
  CHECK(numero(archivo, filas_de("Reciente", 2)) == 1);
  CHECK(numero(archivo, filas_de("Viejo", 1)) == 0);

  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    CHECK(base->anotar_nombres(std::vector<NombreConocido>{{"Repetido", huella(1)}}, kAhora));
    CHECK(base->anotar_nombres(std::vector<NombreConocido>{{"Repetido", huella(3)}}, kAhora + kUnDia));
  }
  CHECK(numero(archivo, filas_de("Repetido", 1)) == 1);
  CHECK(numero(archivo, filas_de("Repetido", 3)) == 0);
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    CHECK(base->anotar_nombres(std::vector<NombreConocido>{{"Repetido", huella(3)}}, kAhora + kMsNombreConocido + 2));
  }
  CHECK(numero(archivo, filas_de("Repetido", 3)) == 1);
  CHECK(numero(archivo, filas_de("Repetido", 1)) == 0);
  borrar_base_de_prueba(archivo);
}

TEST_CASE("FormaVaciaNoSeGuarda") {
  REQUIRE(plegar("-- !!").forma_de_letras.empty());
  REQUIRE(plegar("").forma_de_letras.empty());
  const std::wstring archivo = archivo_de_prueba(L"vacia");
  borrar_base_de_prueba(archivo);
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    CHECK(base->anotar_nombres(std::vector<NombreConocido>{{"-- !!", huella(1)}, {"", huella(2)}}, kAhora));
    CHECK(base->anotar_nombres(std::vector<NombreConocido>{}, kAhora));
  }
  CHECK(numero(archivo, kTodas) == 0);
  borrar_base_de_prueba(archivo);
}

TEST_CASE("TopeDeDiezMilNombres") {
  const std::wstring archivo = archivo_de_prueba(L"tope");
  borrar_base_de_prueba(archivo);
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
  }
  correr_sql(archivo,
             ("WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i+1 FROM n WHERE i<" +
              std::to_string(kMaximoNombresConocidos) +
              ") INSERT INTO nombres SELECT 'RELLENO'||i, 'Relleno'||i, zeroblob(32), " +
              std::to_string(kAhora - 1000) + " FROM n;")
                 .c_str());
  correr_sql(archivo, ("UPDATE nombres SET visto=" + std::to_string(kAhora - kMsNombreConocido - 500) +
                       " WHERE forma='RELLENO77';")
                          .c_str());
  correr_sql(archivo, ("UPDATE nombres SET visto=" + std::to_string(kAhora - kMsNombreConocido - 900) +
                       " WHERE forma='RELLENO88';")
                          .c_str());
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    CHECK(base->anotar_nombres(std::vector<NombreConocido>{{"Escuadron", huella(1)}}, kAhora));
  }
  CHECK(numero(archivo, kTodas) == static_cast<std::int64_t>(kMaximoNombresConocidos));
  CHECK(numero(archivo, filas_de("Escuadron", 1)) == 1);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM nombres WHERE forma='RELLENO88'") == 0);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM nombres WHERE forma='RELLENO77'") == 1);
  borrar_base_de_prueba(archivo);
}

TEST_CASE("ImitadorConfirmadoNoPisaAlOriginal") {
  const std::string imitador = "\xD0\x95" "scuadron";
  REQUIRE(plegar(imitador).forma_de_letras == plegar("Escuadron").forma_de_letras);
  REQUIRE(ventrik::mezcla_alfabetos(plegar(imitador).base));
  REQUIRE_FALSE(ventrik::mezcla_alfabetos(plegar("Escuadron").base));

  const std::wstring archivo = archivo_de_prueba(L"imitador");
  borrar_base_de_prueba(archivo);
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    CHECK(base->anotar_nombres(std::vector<NombreConocido>{{"Escuadron", huella(1)}}, kAhora));
    CHECK(base->anotar_nombres(std::vector<NombreConocido>{{imitador, huella(2)}}, kAhora + 1000));
  }
  CHECK(numero(archivo, kTodas) == 1);
  CHECK(numero(archivo, filas_de("Escuadron", 1)) == 1);
  CHECK(texto(archivo, "SELECT nombre FROM nombres") == "Escuadron");
  CHECK(numero(archivo, "SELECT visto FROM nombres") == static_cast<std::int64_t>(kAhora));

  const std::wstring al_reves = archivo_de_prueba(L"imitador_primero");
  borrar_base_de_prueba(al_reves);
  {
    auto base = BaseDirectorio::abrir(al_reves);
    REQUIRE(base);
    CHECK(base->anotar_nombres(std::vector<NombreConocido>{{imitador, huella(2)}}, kAhora));
    CHECK(base->anotar_nombres(std::vector<NombreConocido>{{"Escuadron", huella(1)}}, kAhora + 1000));
  }
  CHECK(numero(al_reves, kTodas) == 1);
  CHECK(numero(al_reves, filas_de("Escuadron", 1)) == 1);
  CHECK(texto(al_reves, "SELECT nombre FROM nombres") == "Escuadron");
  borrar_base_de_prueba(archivo);
  borrar_base_de_prueba(al_reves);
}
