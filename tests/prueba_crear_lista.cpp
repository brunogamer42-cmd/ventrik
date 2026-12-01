#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <windows.h>

#include "caminos_de_prueba.h"
#include "common/archivos.h"
#include "common/cifrado/boveda.h"
#include "common/cifrado/identidad.h"
#include "common/protocol/directorio_config.h"
#include "common/protocol/hostear.h"
#include "identidad_de_prueba.h"
#include "server/base.h"
#include "server/crear.h"
#include "server/mudanza.h"
#include <doctest/doctest.h>

using ventrik::protocolo::ConfigDeLista;
using ventrik::protocolo::ServidorNuevo;
using ventrik::servidor::Creado;

namespace {

class Carpeta {
 public:
  Carpeta() {
    std::array<wchar_t, MAX_PATH> base{};
    REQUIRE(GetTempPathW(static_cast<DWORD>(base.size()), base.data()) > 0);
    static std::atomic<int> creadas{0};
    ruta_ = std::wstring(base.data()) + L"ventrik_crear_lista_" + std::to_wstring(GetCurrentProcessId()) + L"_" +
            std::to_wstring(++creadas);
  }
  ~Carpeta() { borrar(ruta_); }
  Carpeta(const Carpeta&) = delete;
  Carpeta& operator=(const Carpeta&) = delete;

  const std::wstring& ruta() const { return ruta_; }

 private:
  static void borrar(const std::wstring& carpeta) {
    WIN32_FIND_DATAW encontrado = {};
    const HANDLE busqueda = FindFirstFileW((carpeta + L"\\*").c_str(), &encontrado);
    if (busqueda != INVALID_HANDLE_VALUE) {
      do {
        const std::wstring nombre = encontrado.cFileName;
        if (nombre == L"." || nombre == L"..") {
          continue;
        }
        if ((encontrado.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
          borrar(carpeta + L"\\" + nombre);
        } else {
          DeleteFileW((carpeta + L"\\" + nombre).c_str());
        }
      } while (FindNextFileW(busqueda, &encontrado) != 0);
      FindClose(busqueda);
    }
    RemoveDirectoryW(carpeta.c_str());
  }

  std::wstring ruta_;
};

ServidorNuevo servidor_nuevo() {
  ServidorNuevo nuevo;
  nuevo.nombre = "Casa con lista";
  ventrik::elegir_nivel(nuevo.seguridad, ventrik::Nivel::basico);
  nuevo.dueno = prueba::identidad_de("Dueña de la lista")->publica();
  nuevo.nombre_dueno = "Dueña";
  return nuevo;
}

ConfigDeLista lista_de_prueba() {
  ConfigDeLista lista;
  lista.aparecer = true;
  lista.descripcion = "Charla de amigos";
  lista.etiquetas = {"voz", "amigos"};
  lista.pais = "AR";
  lista.ciudad = "Rosario";
  lista.reglas = "Se amable";
  lista.directorios = {caminos_de_prueba::relay_de_prueba()};
  return lista;
}

std::vector<std::uint8_t> bytes_de(const ConfigDeLista& config) {
  return caminos_de_prueba::escrito(ventrik::protocolo::escribir_config_de_lista, config);
}

bool existe(const std::wstring& ruta) { return GetFileAttributesW(ruta.c_str()) != INVALID_FILE_ATTRIBUTES; }

std::unique_ptr<ventrik::servidor::Base> abrir(const std::wstring& carpeta) {
  auto cargada = ventrik::cifrado::cargar_o_crear_identidad(carpeta, std::nullopt, true);
  REQUIRE(cargada.boveda);
  auto historial = cargada.boveda->derivar(ventrik::cifrado::kEtiquetaHistorial);
  REQUIRE(historial);
  auto base = ventrik::servidor::Base::abrir(carpeta + ventrik::servidor::kArchivoBase, "General", std::move(*historial));
  REQUIRE(base);
  return base;
}

}

TEST_CASE("CrearGuardaLaListaPublica") {
  Carpeta raiz;
  REQUIRE(ventrik::crear_carpetas(raiz.ruta()));
  {
    const std::wstring carpeta = raiz.ruta() + L"\\ConLista";
    auto nuevo = servidor_nuevo();
    nuevo.lista = lista_de_prueba();
    REQUIRE(ventrik::servidor::crear_servidor(carpeta, nuevo, "General") == Creado::hecho);
    auto base = abrir(carpeta);
    const auto guardada = base->leer_config_de_lista();
    REQUIRE(guardada);
    CHECK(bytes_de(*guardada) == bytes_de(nuevo.lista));
    CHECK(guardada->aparecer);
  }
  {
    const std::wstring carpeta = raiz.ruta() + L"\\Sin";
    REQUIRE(ventrik::servidor::crear_servidor(carpeta, servidor_nuevo(), "General") == Creado::hecho);
    auto base = abrir(carpeta);
    const auto guardada = base->leer_config_de_lista();
    REQUIRE(guardada);
    CHECK_FALSE(guardada->aparecer);
  }
  {
    auto nuevo = servidor_nuevo();
    nuevo.lista = lista_de_prueba();
    nuevo.lista.pais = "ar";
    REQUIRE_FALSE(ventrik::protocolo::es_config_de_lista_valida(nuevo.lista));
    CHECK(ventrik::servidor::crear_servidor(raiz.ruta() + L"\\Rota", nuevo, "General") != Creado::hecho);
    CHECK_FALSE(existe(raiz.ruta() + L"\\Rota"));
  }
}
