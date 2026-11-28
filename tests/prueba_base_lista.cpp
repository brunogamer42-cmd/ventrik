#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include <windows.h>

#include <gsl/gsl>
#include <sqlite3.h>

#include "caminos_de_prueba.h"
#include "common/protocol/bytes.h"
#include "common/protocol/directorio_config.h"
#include "common/utf.h"
#include "server/base.h"
#include "server/consulta.h"
#include <doctest/doctest.h>

using namespace ventrik::servidor;
using ventrik::protocolo::Categoria;
using ventrik::protocolo::ConfigDeLista;

static_assert(std::is_same_v<decltype(&Base::leer_config_de_lista), std::optional<ConfigDeLista> (Base::*)()>);
static_assert(std::is_same_v<decltype(&Base::guardar_config_de_lista), bool (Base::*)(const ConfigDeLista&)>);

namespace {
std::wstring archivo_de_prueba(const wchar_t* nombre) {
  std::array<wchar_t, MAX_PATH> carpeta{};
  REQUIRE(GetTempPathW(static_cast<DWORD>(carpeta.size()), carpeta.data()) > 0);
  return std::wstring(carpeta.data()) + L"ventrik_base_lista_" + std::to_wstring(GetCurrentProcessId()) + L"_" +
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

std::unique_ptr<Base> abrir(const std::wstring& archivo) {
  auto base = Base::abrir(archivo, "General");
  REQUIRE(base);
  return base;
}

std::vector<std::uint8_t> bytes_de(const ConfigDeLista& config) {
  ventrik::protocolo::Escritor escritor;
  ventrik::protocolo::escribir_config_de_lista(escritor, config);
  REQUIRE(escritor.ok());
  return escritor.datos();
}

std::vector<std::uint8_t> bytes_de(const std::optional<ConfigDeLista>& config) {
  REQUIRE(config);
  return bytes_de(*config);
}

ventrik::protocolo::RelayConocido directorio_de(std::uint8_t semilla) {
  auto relay = caminos_de_prueba::relay_de_prueba();
  relay.nombre = "Directorio " + std::to_string(semilla);
  relay.huella = caminos_de_prueba::huella_de(semilla);
  return relay;
}

ConfigDeLista config_completa() {
  ConfigDeLista config;
  config.aparecer = true;
  config.oficial = false;
  config.oficial_local = true;
  auto otro = directorio_de(50);
  otro.nombre.clear();
  otro.camino = caminos_de_prueba::camino_ip("198.51.100.7:7703");
  config.directorios = {directorio_de(10), otro};
  config.descripcion = "Charla de amigos";
  config.categoria = static_cast<Categoria>(2);
  config.etiquetas = {"musica", "juegos"};
  config.pais = "AR";
  config.ciudad = "Rosario";
  config.reglas = "Sean amables";
  return config;
}

ConfigDeLista config_con_directorios(std::size_t cuantos) {
  ConfigDeLista config;
  for (std::size_t i = 0; i < cuantos; ++i) {
    config.directorios.push_back(directorio_de(static_cast<std::uint8_t>(3 * i + 1)));
  }
  return config;
}
}

TEST_CASE("BaseListaDeFabrica") {
  auto base = Base::abrir(L"", "General");
  REQUIRE(base);
  const auto leida = base->leer_config_de_lista();
  REQUIRE(leida);
  CHECK(bytes_de(leida) == bytes_de(ConfigDeLista{}));
  CHECK_FALSE(leida->aparecer);
  CHECK(leida->oficial);
  CHECK_FALSE(leida->oficial_local);
  CHECK(leida->directorios.empty());
  CHECK(leida->descripcion.empty());
  CHECK(leida->etiquetas.empty());
  CHECK(leida->pais.empty());
  CHECK(leida->ciudad.empty());
  CHECK(leida->reglas.empty());
  CHECK(leida->categoria == ConfigDeLista{}.categoria);
}

TEST_CASE("BaseListaOficialLocalDeFabricaApagada") {
  const std::wstring archivo = archivo_de_prueba(L"local");
  borrar_base_de_prueba(archivo);
  {
    auto base = abrir(archivo);
    CHECK_FALSE(base->leer_config_de_lista()->oficial_local);
    ConfigDeLista config;
    REQUIRE(base->guardar_config_de_lista(config));
    CHECK_FALSE(base->leer_config_de_lista()->oficial_local);
    config.oficial_local = true;
    REQUIRE(base->guardar_config_de_lista(config));
    CHECK(base->leer_config_de_lista()->oficial_local);
  }
  CHECK(numero(archivo, "SELECT valor FROM config WHERE clave = 'lista_oficial_local'") == 1);
  {
    auto base = abrir(archivo);
    CHECK(base->leer_config_de_lista()->oficial_local);
    ConfigDeLista config;
    REQUIRE(base->guardar_config_de_lista(config));
  }
  CHECK(numero(archivo, "SELECT valor FROM config WHERE clave = 'lista_oficial_local'") == 0);
  {
    auto base = abrir(archivo);
    CHECK_FALSE(base->leer_config_de_lista()->oficial_local);
  }
  borrar_base_de_prueba(archivo);
}

TEST_CASE("BaseListaIdaYVuelta") {
  const std::wstring archivo = archivo_de_prueba(L"ida");
  borrar_base_de_prueba(archivo);
  const ConfigDeLista completa = config_completa();
  REQUIRE(ventrik::protocolo::es_config_de_lista_valida(completa));
  {
    auto base = abrir(archivo);
    REQUIRE(base->guardar_config_de_lista(completa));
    CHECK(bytes_de(base->leer_config_de_lista()) == bytes_de(completa));
  }
  CHECK(numero(archivo, "SELECT COUNT(*) FROM directorios") == 2);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM config WHERE clave IN ('lista_aparecer', 'lista_oficial',"
                        " 'lista_oficial_local', 'lista_categoria')") == 4);
  {
    auto base = abrir(archivo);
    const auto leida = base->leer_config_de_lista();
    REQUIRE(leida);
    CHECK(bytes_de(leida) == bytes_de(completa));
    CHECK(leida->aparecer);
    CHECK_FALSE(leida->oficial);
    CHECK(leida->oficial_local);
    CHECK(leida->directorios.size() == 2);
    CHECK(leida->directorios[0].nombre == "Directorio 10");
    CHECK(leida->directorios[1].nombre.empty());
    CHECK(leida->etiquetas == std::vector<std::string>{"musica", "juegos"});
    CHECK(leida->pais == "AR");
    CHECK(leida->ciudad == "Rosario");
    CHECK(leida->reglas == "Sean amables");
    ConfigDeLista menos = completa;
    menos.directorios.pop_back();
    menos.etiquetas = {"juegos"};
    menos.ciudad.clear();
    menos.aparecer = false;
    REQUIRE(base->guardar_config_de_lista(menos));
    CHECK(bytes_de(base->leer_config_de_lista()) == bytes_de(menos));
    ConfigDeLista de_fabrica;
    REQUIRE(base->guardar_config_de_lista(de_fabrica));
    CHECK(bytes_de(base->leer_config_de_lista()) == bytes_de(de_fabrica));
  }
  CHECK(numero(archivo, "SELECT COUNT(*) FROM directorios") == 0);
  borrar_base_de_prueba(archivo);
}

TEST_CASE("BaseListaInvalidaNoSeGuarda") {
  const std::wstring archivo = archivo_de_prueba(L"invalida");
  borrar_base_de_prueba(archivo);
  const ConfigDeLista completa = config_completa();
  {
    auto base = abrir(archivo);
    REQUIRE(base->guardar_config_de_lista(completa));
    ConfigDeLista mala = completa;
    mala.categoria = static_cast<Categoria>(0);
    CHECK_FALSE(base->guardar_config_de_lista(mala));
    mala = completa;
    mala.pais = "A";
    CHECK_FALSE(base->guardar_config_de_lista(mala));
    mala = completa;
    mala.directorios.push_back(mala.directorios[0]);
    CHECK_FALSE(base->guardar_config_de_lista(mala));
    mala = completa;
    mala.descripcion.assign(ventrik::protocolo::kMaximoBytesDescripcion + 1, 'x');
    CHECK_FALSE(base->guardar_config_de_lista(mala));
    CHECK(bytes_de(base->leer_config_de_lista()) == bytes_de(completa));
  }
  const auto leer = [&] {
    auto base = abrir(archivo);
    return base->leer_config_de_lista();
  };
  CHECK(bytes_de(leer()) == bytes_de(completa));
  for (const char* sql : {"UPDATE config SET valor = 7 WHERE clave = 'lista_aparecer';",
                          "UPDATE config SET valor = 2 WHERE clave = 'lista_oficial';",
                          "UPDATE config SET valor = -1 WHERE clave = 'lista_oficial_local';",
                          "UPDATE config SET valor = 0 WHERE clave = 'lista_categoria';",
                          "UPDATE config SET valor = 99 WHERE clave = 'lista_categoria';",
                          "UPDATE directorios SET directorio = x'0102' WHERE orden = 0;",
                          "UPDATE textos SET valor = 'a' WHERE clave = 'lista_pais';"}) {
    CAPTURE(sql);
    {
      auto base = abrir(archivo);
      REQUIRE(base->guardar_config_de_lista(completa));
    }
    correr_sql(archivo, sql);
    CHECK_FALSE(leer());
  }
  borrar_base_de_prueba(archivo);
}

TEST_CASE("BaseDe10PasaA11ConListaDeFabrica") {
  const std::wstring archivo = archivo_de_prueba(L"diez");
  borrar_base_de_prueba(archivo);
  {
    auto base = abrir(archivo);
    REQUIRE(base->guardar_texto("nombre", "Casa de Ana"));
    REQUIRE(base->guardar_config_de_lista(config_completa()));
  }
  correr_sql(archivo,
             "DROP TABLE IF EXISTS directorios; DELETE FROM config WHERE clave LIKE 'lista_%';"
             " DELETE FROM textos WHERE clave LIKE 'lista_%'; PRAGMA user_version=10;");
  CHECK(numero(archivo, "SELECT COUNT(*) FROM sqlite_master WHERE name = 'directorios'") == 0);
  CHECK(numero(archivo, "PRAGMA user_version") == 10);
  {
    auto base = abrir(archivo);
    CHECK(base->texto_guardado("nombre") == "Casa de Ana");
    const auto leida = base->leer_config_de_lista();
    REQUIRE(leida);
    CHECK(bytes_de(leida) == bytes_de(ConfigDeLista{}));
    REQUIRE(base->guardar_config_de_lista(config_completa()));
  }
  CHECK(numero(archivo, "PRAGMA user_version") == 11);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM sqlite_master WHERE name = 'directorios'") == 1);
  {
    auto base = abrir(archivo);
    CHECK(bytes_de(base->leer_config_de_lista()) == bytes_de(config_completa()));
    CHECK(base->texto_guardado("nombre") == "Casa de Ana");
  }
  CHECK(numero(archivo, "PRAGMA user_version") == 11);
  borrar_base_de_prueba(archivo);
}

TEST_CASE("BaseListaNueveDirectoriosNoSeGuarda") {
  const std::wstring archivo = archivo_de_prueba(L"nueve");
  borrar_base_de_prueba(archivo);
  const ConfigDeLista ocho = config_con_directorios(ventrik::protocolo::kMaximoDirectoriosAgregados);
  const ConfigDeLista nueve = config_con_directorios(ventrik::protocolo::kMaximoDirectoriosAgregados + 1);
  REQUIRE(ocho.directorios.size() == ventrik::protocolo::kMaximoDirectoriosAgregados);
  REQUIRE(ventrik::protocolo::es_config_de_lista_valida(ocho));
  {
    auto base = abrir(archivo);
    REQUIRE(base->guardar_config_de_lista(ocho));
    CHECK_FALSE(base->guardar_config_de_lista(nueve));
    CHECK(bytes_de(base->leer_config_de_lista()) == bytes_de(ocho));
  }
  CHECK(numero(archivo, "SELECT COUNT(*) FROM directorios") == 8);
  correr_sql(archivo, "INSERT INTO directorios(orden, directorio) SELECT 100, directorio FROM directorios WHERE orden = 0;");
  CHECK(numero(archivo, "SELECT COUNT(*) FROM directorios") == 9);
  {
    auto base = abrir(archivo);
    CHECK_FALSE(base->leer_config_de_lista());
  }
  borrar_base_de_prueba(archivo);
}
