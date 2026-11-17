#include <chrono>
#include <cstdint>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>

#include <windows.h>

#include "antivirus_falso.h"
#include "common/archivos.h"
#include "common/carpeta_de_archivos.h"
#include "common/cifrado/boveda.h"
#include "common/cifrado/identidad.h"
#include "common/niveles.h"
#include "common/protocol/caminos.h"
#include "common/protocol/hostear.h"
#include "identidad_de_prueba.h"
#include "server/crear.h"
#include "common/textos.h"
#include "server/base.h"
#include "server/mudanza.h"
#include "servidor_de_prueba.h"
#include "servidor_externo.h"
#include <doctest/doctest.h>

namespace {
using namespace prueba;
using namespace std::chrono_literals;
namespace falso = ventrik::antivirus::falso;

std::string linea_de_puerto(std::uint16_t puerto) {
  return std::string(ventrik::texto(ventrik::idioma_de_windows(), ventrik::Clave::servidor_puerto)) + " " +
         std::to_string(puerto) + "\r\n";
}

bool sale_con_puerto(const std::wstring& exe, const std::wstring& carpeta, const std::wstring& salida,
                     std::vector<std::wstring> extra, std::uint16_t puerto) {
  std::vector<std::wstring> args = {L"--carpeta", carpeta, L"--local"};
  args.insert(args.end(), extra.begin(), extra.end());
  const Proceso proceso(exe, args, salida);
  const std::string listo = linea_de_puerto(puerto);
  return esperar_que([&] { return leer_todo(salida).find(listo) != std::string::npos || !proceso.vivo(); }, 20s) &&
         leer_todo(salida).find(listo) != std::string::npos;
}
}

TEST_CASE("PuertoGuardadoExe69: ventrik_servidor.exe sin --puerto abre el guardado y con --puerto el pedido") {
  const std::wstring exe = falso::carpeta_del_exe() + L"\\ventrik_servidor.exe";
  REQUIRE(falso::existe(exe));
  falso::CarpetaTemporal temporal{L"puerto_guardado_exe"};
  const std::wstring carpeta = temporal.ruta + L"\\servidor";
  REQUIRE(ventrik::crear_carpetas(carpeta));
  ventrik::protocolo::ServidorNuevo nuevo;
  nuevo.nombre = "Casa";
  ventrik::elegir_nivel(nuevo.seguridad, ventrik::Nivel::basico);
  nuevo.dueno = prueba::identidad_de("Dueno")->publica();
  nuevo.nombre_dueno = "Dueno";
  REQUIRE(ventrik::servidor::crear_servidor(carpeta, nuevo, "General") == ventrik::servidor::Creado::hecho);
  const std::uint16_t guardado = puerto_libre();
  const std::uint16_t pedido = puerto_libre();
  REQUIRE(guardado != pedido);
  {
    auto cargada = ventrik::cifrado::cargar_o_crear_identidad(carpeta, std::nullopt, true);
    REQUIRE(cargada.boveda);
    auto clave = cargada.boveda->derivar(ventrik::cifrado::kEtiquetaHistorial);
    REQUIRE(clave);
    auto base = ventrik::servidor::Base::abrir(carpeta + ventrik::servidor::kArchivoBase, "General", std::move(*clave));
    REQUIRE(base);
    ventrik::protocolo::ConfigDeRed config;
    config.puerto = guardado;
    REQUIRE(base->guardar_config_de_red(config));
  }
  CHECK(sale_con_puerto(exe, carpeta, temporal.ruta + L"\\sin.txt", {}, guardado));
  CHECK(sale_con_puerto(exe, carpeta, temporal.ruta + L"\\pedido.txt", {L"--puerto", std::to_wstring(pedido)}, pedido));
}
