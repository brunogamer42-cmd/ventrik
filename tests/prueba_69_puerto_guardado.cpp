#include <array>
#include <cstdint>
#include <memory>
#include <ostream>
#include <string>
#include <string_view>

#include <windows.h>

#include "common/archivos.h"
#include "common/carpeta_de_archivos.h"
#include "common/cifrado/boveda.h"
#include "common/cifrado/identidad.h"
#include "common/protocol/caminos.h"
#include "common/niveles.h"
#include "common/protocol/hostear.h"
#include "common/red/red.h"
#include "server/base.h"
#include "server/crear.h"
#include "server/mudanza.h"
#include "server/servidor.h"
#include "identidad_de_prueba.h"
#include "servidor_de_prueba.h"
#include "servidor_externo.h"
#include <doctest/doctest.h>

namespace {

std::wstring carpeta_nueva() {
  std::array<wchar_t, MAX_PATH> base{};
  REQUIRE(GetTempPathW(static_cast<DWORD>(base.size()), base.data()) > 0);
  const std::wstring ruta = std::wstring(base.data()) + L"ventrik_puerto_guardado_" + std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(GetTickCount());
  REQUIRE(ventrik::crear_carpetas(ruta));
  return ruta;
}

std::uint16_t puerto_al_escuchar(std::uint16_t guardado, std::uint16_t pedido, bool de_la_config) {
  const std::wstring carpeta = carpeta_nueva();
  ventrik::protocolo::ServidorNuevo nuevo;
  nuevo.nombre = "Casa";
  ventrik::elegir_nivel(nuevo.seguridad, ventrik::Nivel::basico);
  nuevo.dueno = prueba::identidad_de("Dueño")->publica();
  nuevo.nombre_dueno = "Dueño";
  REQUIRE(ventrik::servidor::crear_servidor(carpeta, nuevo, "General") == ventrik::servidor::Creado::hecho);
  auto cargada = ventrik::cifrado::cargar_o_crear_identidad(carpeta, std::nullopt, true);
  REQUIRE(cargada.identidad);
  REQUIRE(cargada.boveda);
  const auto clave = [&] {
    auto derivada = cargada.boveda->derivar(ventrik::cifrado::kEtiquetaHistorial);
    REQUIRE(derivada);
    return std::move(*derivada);
  };
  {
    auto base = ventrik::servidor::Base::abrir(carpeta + ventrik::servidor::kArchivoBase, "General", clave());
    REQUIRE(base);
    ventrik::protocolo::ConfigDeRed config;
    config.puerto = guardado;
    REQUIRE(base->guardar_config_de_red(config));
  }
  ventrik::servidor::Opciones opciones;
  opciones.escuchar = {prueba::kLocal, pedido};
  opciones.puerto_de_la_config = de_la_config;
  opciones.nombre_general = "General";
  opciones.archivo_base = carpeta + ventrik::servidor::kArchivoBase;
  opciones.archivo_publico = carpeta + ventrik::protocolo::kArchivoPublico;
  ventrik::servidor::Servidor servidor(
      *cargada.identidad, opciones,
      [](ventrik::servidor::Evento, const ventrik::red::Direccion&, const std::string&) {});
  servidor.clave_del_historial(clave());
  REQUIRE(servidor.escuchar());
  return servidor.puerto();
}

}

TEST_CASE("PuertoGuardado69: con puerto_de_la_config el servidor abre el puerto guardado") {
  const std::uint16_t guardado = prueba::puerto_libre();
  CHECK(puerto_al_escuchar(guardado, 0, true) == guardado);
}

TEST_CASE("PuertoGuardado69: sin puerto_de_la_config se respeta el pedido") {
  const std::uint16_t guardado = prueba::puerto_libre();
  const std::uint16_t pedido = prueba::puerto_libre();
  REQUIRE(guardado != pedido);
  CHECK(puerto_al_escuchar(guardado, pedido, false) == pedido);
}

TEST_CASE("PuertoGuardado69: el puerto de la busqueda en la red local no se toma como guardado") {
  const std::uint16_t pedido = prueba::puerto_libre();
  REQUIRE(pedido != ventrik::red::kPuertoRedLocal);
  CHECK(puerto_al_escuchar(ventrik::red::kPuertoRedLocal, pedido, true) == pedido);
}
