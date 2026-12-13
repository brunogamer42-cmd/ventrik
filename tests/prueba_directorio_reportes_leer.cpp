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
using ventrik::directorio::FilaDeReporte;
using ventrik::directorio::ReporteDelBuzon;
using ventrik::directorio::SecretoDeReporte;
using ventrik::protocolo::EstadoDeReporte;
using ventrik::servidor::Consulta;
using ventrik::servidor::ejecutar;

namespace {
constexpr std::uint64_t kHora = 3600000;

std::wstring archivo_de_prueba(const wchar_t* nombre) {
  std::array<wchar_t, MAX_PATH> carpeta{};
  REQUIRE(GetTempPathW(static_cast<DWORD>(carpeta.size()), carpeta.data()) > 0);
  return std::wstring(carpeta.data()) + L"ventrik_reportes_leer_" + std::to_wstring(GetCurrentProcessId()) + L"_" +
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

ReporteDelBuzon reporte(std::uint8_t relleno, std::uint64_t recibido, const char* texto = "algo anda mal") {
  ReporteDelBuzon nuevo;
  nuevo.secreto.fill(relleno);
  nuevo.tipo = 1;
  nuevo.version = "0.7.5";
  nuevo.compilacion = 1;
  nuevo.recibido = recibido;
  nuevo.texto = texto;
  nuevo.tamano = 50;
  return nuevo;
}

std::unique_ptr<BaseDirectorio> con_tres_reportes(const std::wstring& archivo) {
  borrar_base_de_prueba(archivo);
  auto base = BaseDirectorio::abrir(archivo);
  REQUIRE(base);
  REQUIRE(base->guardar_reporte(reporte(1, 1 * kHora)).numero == 1);
  REQUIRE(base->guardar_reporte(reporte(2, 3 * kHora)).numero == 2);
  REQUIRE(base->guardar_reporte(reporte(3, 2 * kHora)).numero == 3);
  return base;
}
}

TEST_CASE("UltimosAbiertosDelMasNuevo") {
  const std::wstring archivo = archivo_de_prueba(L"ultimos");
  auto base = con_tres_reportes(archivo);
  CHECK(base->reportes_abiertos() == 3);
  const auto todos = base->ultimos_abiertos(10);
  REQUIRE(todos.size() == 3);
  CHECK(todos[0].numero == 2);
  CHECK(todos[1].numero == 3);
  CHECK(todos[2].numero == 1);
  CHECK_FALSE(todos[0].danada);
  CHECK(todos[0].reporte.texto == "algo anda mal");
  CHECK(todos[0].reporte.version == "0.7.5");
  const auto dos = base->ultimos_abiertos(2);
  REQUIRE(dos.size() == 2);
  CHECK(dos[0].numero == 2);
  CHECK(dos[1].numero == 3);
  CHECK(base->ultimos_abiertos(0).empty());
  REQUIRE(base->marcar_reportes(2, 2, EstadoDeReporte::resuelto, 5 * kHora) == 1);
  CHECK(base->reportes_abiertos() == 2);
  const auto abiertos = base->ultimos_abiertos(10);
  REQUIRE(abiertos.size() == 2);
  CHECK(abiertos[0].numero == 3);
  CHECK(abiertos[1].numero == 1);
  const auto resuelto = base->reporte(2);
  REQUIRE(resuelto.has_value());
  CHECK(resuelto->numero == 2);
  CHECK(resuelto->estado == 3);
  CHECK_FALSE(base->reporte(99).has_value());
  base.reset();
  borrar_base_de_prueba(archivo);
}

TEST_CASE("ResolverBorraElContacto") {
  const std::wstring archivo = archivo_de_prueba(L"contacto");
  borrar_base_de_prueba(archivo);
  auto base = BaseDirectorio::abrir(archivo);
  REQUIRE(base);
  ReporteDelBuzon con_contacto = reporte(1, kHora);
  con_contacto.contacto = "yo@example.com";
  REQUIRE(base->guardar_reporte(con_contacto).numero == 1);
  ReporteDelBuzon otro = reporte(2, kHora);
  otro.contacto = "otro@example.com";
  REQUIRE(base->guardar_reporte(otro).numero == 2);
  CHECK(base->marcar_reportes(1, 2, EstadoDeReporte::visto, 2 * kHora) == 2);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes WHERE contacto IS NOT NULL") == 2);
  CHECK(base->marcar_reportes(1, 1, EstadoDeReporte::resuelto, 3 * kHora) == 1);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes WHERE numero = 1 AND contacto IS NULL") == 1);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes WHERE numero = 2 AND contacto IS NOT NULL") == 1);
  CHECK(numero(archivo, "SELECT cambiado FROM reportes WHERE numero = 1") == 3 * static_cast<std::int64_t>(kHora));
  base.reset();
  borrar_base_de_prueba(archivo);
}

TEST_CASE("MarcarNoVuelveAtras") {
  const std::wstring archivo = archivo_de_prueba(L"atras");
  auto base = con_tres_reportes(archivo);
  CHECK(base->marcar_reportes(1, 1, EstadoDeReporte::resuelto, 4 * kHora) == 1);
  CHECK(base->marcar_reportes(1, 1, EstadoDeReporte::nuevo, 5 * kHora) == 0);
  CHECK(base->marcar_reportes(1, 1, EstadoDeReporte::visto, 5 * kHora) == 0);
  CHECK(base->marcar_reportes(1, 1, EstadoDeReporte::resuelto, 6 * kHora) == 0);
  CHECK(base->marcar_reportes(2, 2, EstadoDeReporte::visto, 5 * kHora) == 1);
  CHECK(base->marcar_reportes(2, 2, EstadoDeReporte::visto, 6 * kHora) == 0);
  CHECK(base->marcar_reportes(2, 2, EstadoDeReporte::desconocido, 6 * kHora) == 0);
  CHECK(numero(archivo, "SELECT estado FROM reportes WHERE numero = 1") == 3);
  CHECK(numero(archivo, "SELECT cambiado FROM reportes WHERE numero = 1") == 4 * static_cast<std::int64_t>(kHora));
  CHECK(numero(archivo, "SELECT estado FROM reportes WHERE numero = 2") == 2);
  CHECK(numero(archivo, "SELECT cambiado FROM reportes WHERE numero = 2") == 5 * static_cast<std::int64_t>(kHora));
  base.reset();
  borrar_base_de_prueba(archivo);
}

TEST_CASE("MarcarRango") {
  const std::wstring archivo = archivo_de_prueba(L"rango");
  auto base = con_tres_reportes(archivo);
  CHECK(base->marcar_reportes(3, 2, EstadoDeReporte::visto, 4 * kHora) == 0);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes WHERE estado = 1") == 3);
  CHECK(base->marcar_reportes(1, 2, EstadoDeReporte::visto, 4 * kHora + 123456) == 2);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes WHERE estado = 2") == 2);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes WHERE estado = 1 AND numero = 3") == 1);
  CHECK(numero(archivo, "SELECT cambiado FROM reportes WHERE numero = 1") == 4 * static_cast<std::int64_t>(kHora));
  CHECK(numero(archivo, "SELECT cambiado % 3600000 FROM reportes WHERE numero = 2") == 0);
  CHECK(base->marcar_reportes(1, 99, EstadoDeReporte::resuelto, 5 * kHora) == 3);
  CHECK(base->marcar_reportes(50, 99, EstadoDeReporte::resuelto, 5 * kHora) == 0);
  CHECK(base->reportes_abiertos() == 0);
  base.reset();
  borrar_base_de_prueba(archivo);
}

TEST_CASE("FilaDanadaNoTiraNada") {
  const std::wstring archivo = archivo_de_prueba(L"danada");
  borrar_base_de_prueba(archivo);
  auto base = BaseDirectorio::abrir(archivo);
  REQUIRE(base);
  REQUIRE(base->guardar_reporte(reporte(1, 1 * kHora)).numero == 1);
  correr_sql(archivo,
             "INSERT INTO reportes(secreto, tipo, version, compilacion, cierre, estado, recibido, cambiado, texto, tamano) "
             "VALUES(x'0102030405', 1, '', 1, 0, 1, 2 * 3600000, 2 * 3600000, 'secreto corto', 10)");
  correr_sql(archivo,
             "INSERT INTO reportes(secreto, tipo, version, compilacion, cierre, estado, recibido, cambiado, texto, tamano) "
             "VALUES(randomblob(32), 99, '', 1, 0, 1, 3 * 3600000, 3 * 3600000, 'tipo raro', 10)");
  correr_sql(archivo,
             "INSERT INTO reportes(secreto, tipo, version, compilacion, cierre, estado, recibido, cambiado, texto, tamano) "
             "VALUES(randomblob(32), 1, '', 1, 0, 9, 4 * 3600000, 4 * 3600000, 'estado raro', 10)");
  correr_sql(archivo,
             "INSERT INTO reportes(secreto, tipo, version, compilacion, cierre, estado, recibido, cambiado, texto, tamano) "
             "VALUES(randomblob(32), 1, '', 1, 0, 1, 5 * 3600000, 5 * 3600000, CAST(x'FFFE' AS TEXT), 10)");
  correr_sql(archivo,
             "INSERT INTO reportes(secreto, tipo, version, compilacion, cierre, estado, recibido, cambiado, texto, tamano) "
             "VALUES(randomblob(32), 'abc', '', 1, 0, 1, 6 * 3600000, 6 * 3600000, 'tipo texto', 10)");
  const auto abiertos = base->ultimos_abiertos(50);
  REQUIRE(abiertos.size() == 5);
  CHECK(base->reportes_abiertos() == 5);
  int sanas = 0;
  int danadas = 0;
  for (const auto& fila : abiertos) {
    CHECK(fila.numero >= 1);
    CHECK(fila.numero <= 6);
    (fila.danada ? danadas : sanas) += 1;
  }
  CHECK(sanas == 1);
  CHECK(danadas == 4);
  CHECK_FALSE(abiertos.back().danada);
  CHECK(abiertos.back().numero == 1);
  const auto estado_raro = base->reporte(4);
  REQUIRE(estado_raro.has_value());
  CHECK(estado_raro->danada);
  CHECK(estado_raro->numero == 4);
  CHECK(base->reporte(2)->danada);
  CHECK(base->reporte(3)->danada);
  CHECK(base->reporte(5)->danada);
  CHECK(base->reporte(6)->danada);
  base.reset();
  borrar_base_de_prueba(archivo);
}

TEST_CASE("VerNoReabreUnResuelto") {
  const std::wstring archivo = archivo_de_prueba(L"ver");
  auto base = con_tres_reportes(archivo);
  REQUIRE(base->marcar_reportes(1, 1, EstadoDeReporte::resuelto, 4 * kHora) == 1);
  CHECK(base->marcar_reportes(1, 3, EstadoDeReporte::visto, 5 * kHora) == 2);
  CHECK(numero(archivo, "SELECT estado FROM reportes WHERE numero = 1") == 3);
  CHECK(numero(archivo, "SELECT cambiado FROM reportes WHERE numero = 1") == 4 * static_cast<std::int64_t>(kHora));
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes WHERE estado = 2") == 2);
  const auto resuelto = base->reporte(1);
  REQUIRE(resuelto.has_value());
  CHECK(resuelto->estado == 3);
  base.reset();
  borrar_base_de_prueba(archivo);
}

TEST_CASE("ResueltoEsTodoONada") {
  const std::wstring archivo = archivo_de_prueba(L"todo_o_nada");
  borrar_base_de_prueba(archivo);
  auto base = BaseDirectorio::abrir(archivo);
  REQUIRE(base);
  ReporteDelBuzon con_contacto = reporte(0, kHora);
  con_contacto.contacto = "yo@example.com";
  for (int i = 1; i <= 200; ++i) {
    con_contacto.secreto.fill(0);
    con_contacto.secreto[0] = static_cast<std::uint8_t>(i);
    con_contacto.secreto[1] = static_cast<std::uint8_t>(i >> 8);
    REQUIRE(base->guardar_reporte(con_contacto).como == AlGuardar::guardado);
  }
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes WHERE estado = 1") == 200);
  correr_sql(archivo, "CREATE UNIQUE INDEX choque_de_cambiado ON reportes(estado, cambiado) WHERE estado = 3");
  CHECK(base->marcar_reportes(1, 200, EstadoDeReporte::resuelto, 3 * kHora) == 0);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes WHERE estado = 1") == 200);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes WHERE estado = 3") == 0);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM reportes WHERE contacto IS NOT NULL") == 200);
  CHECK(base->reportes_abiertos() == 200);
  base.reset();
  borrar_base_de_prueba(archivo);
}
