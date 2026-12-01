#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <winsock2.h>
#include <windows.h>

#include <gsl/gsl>
#include <sqlite3.h>

#include "caminos_de_prueba.h"
#include "common/cifrado/clave.h"
#include "common/protocol/directorio_config.h"
#include "common/red/red.h"
#include "common/utf.h"
#include "identidad_de_prueba.h"
#include "server/base.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

using namespace prueba;
using ventrik::servidor::Evento;

namespace {

std::wstring base_de_prueba() {
  std::array<wchar_t, MAX_PATH> carpeta{};
  REQUIRE(GetTempPathW(static_cast<DWORD>(carpeta.size()), carpeta.data()) > 0);
  const std::wstring archivo =
      std::wstring(carpeta.data()) + L"ventrik_servidor_lista_carga_" + std::to_wstring(GetCurrentProcessId()) + L".db";
  for (const auto* final : {L"", L"-wal", L"-shm"}) {
    DeleteFileW((archivo + final).c_str());
  }
  return archivo;
}

void borrar_base(const std::wstring& archivo) {
  for (const auto* final : {L"", L"-wal", L"-shm"}) {
    DeleteFileW((archivo + final).c_str());
  }
}

void correr_sql(const std::wstring& archivo, const char* sql) {
  sqlite3* base = nullptr;
  REQUIRE(sqlite3_open_v2(ventrik::a_utf8(archivo).c_str(), &base, SQLITE_OPEN_READWRITE, nullptr) == SQLITE_OK);
  const auto cerrar = gsl::finally([base] { sqlite3_close(base); });
  REQUIRE(sqlite3_exec(base, sql, nullptr, nullptr, nullptr) == SQLITE_OK);
}

ventrik::protocolo::ConfigDeLista lista_de_prueba() {
  ventrik::protocolo::ConfigDeLista lista;
  lista.aparecer = true;
  lista.descripcion = "Charla de amigos";
  lista.etiquetas = {"voz", "amigos"};
  lista.pais = "AR";
  lista.ciudad = "Rosario";
  lista.reglas = "Se amable";
  lista.directorios = {caminos_de_prueba::relay_de_prueba()};
  return lista;
}

ventrik::servidor::Opciones opciones_de_prueba(const std::wstring& archivo) {
  ventrik::servidor::Opciones opciones;
  opciones.proteccion.fallas_para_bloquear = 1000;
  opciones.codigo_dueno = ventrik::cifrado::CodigoDueno::generar();
  opciones.archivo_base = archivo;
  return opciones;
}

}

TEST_CASE("ListaGuardadaSeCargaAlArrancar") {
  const std::wstring archivo = base_de_prueba();
  {
    auto base = ventrik::servidor::Base::abrir(archivo, "General");
    REQUIRE(base);
    REQUIRE(base->guardar_config_de_lista(lista_de_prueba()));
  }
  {
    ServidorDePrueba servidor(opciones_de_prueba(archivo));
    CHECK(servidor.cuantos(Evento::lista_danada) == 0);
  }
  borrar_base(archivo);
}

TEST_CASE("BaseViejaArrancaSinLista") {
  const std::wstring archivo = base_de_prueba();
  {
    auto base = ventrik::servidor::Base::abrir(archivo, "General");
    REQUIRE(base);
  }
  correr_sql(archivo,
             "DELETE FROM directorios; DELETE FROM config WHERE clave LIKE 'lista_%';"
             " DELETE FROM textos WHERE clave LIKE 'lista_%';");
  {
    ServidorDePrueba servidor(opciones_de_prueba(archivo));
    CHECK(servidor.cuantos(Evento::lista_danada) == 0);
  }
  borrar_base(archivo);
}

TEST_CASE("ListaGuardadaInvalidaAvisaLaCausa") {
  const std::wstring archivo = base_de_prueba();
  {
    auto base = ventrik::servidor::Base::abrir(archivo, "General");
    REQUIRE(base);
    REQUIRE(base->guardar_config_de_lista(lista_de_prueba()));
  }
  correr_sql(archivo, "UPDATE config SET valor = 7 WHERE clave = 'lista_aparecer';");
  {
    auto opciones = opciones_de_prueba(archivo);
    opciones.escuchar = ventrik::red::Direccion{0, 0};
    opciones.nombre_general = "General";
    std::atomic<int> avisos{0};
    auto identidad = identidad_nueva();
    ventrik::servidor::Servidor servidor(identidad, opciones,
                                         [&avisos](Evento evento, const ventrik::red::Direccion&, const std::string&) {
                                           if (evento == Evento::lista_danada) {
                                             ++avisos;
                                           }
                                         });
    servidor.clave_del_historial(ventrik::cifrado::copiar(clave_de_segundo_paso().bytes()));
    servidor.clave_del_segundo_paso(ventrik::cifrado::copiar(clave_de_segundo_paso().bytes()));
    servidor.clave_de_archivos(ventrik::cifrado::copiar(clave_de_segundo_paso().bytes()));
    CHECK_FALSE(servidor.escuchar());
    CHECK(avisos == 1);
  }
  borrar_base(archivo);
}
