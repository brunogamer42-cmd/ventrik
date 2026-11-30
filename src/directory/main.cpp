#include "directory/arranque_directorio.h"

#include <windows.h>

#include <memory>
#include <optional>
#include <string>

#include "common/archivos.h"
#include "common/cifrado/identidad.h"
#include "common/cifrado/inicio.h"
#include "common/proceso.h"
#include "common/protocol/hostear.h"
#include "common/red/red.h"
#include "common/sin_administrador.h"
#include "common/textos.h"
#include "common/utf.h"
#include "directory/base_directorio.h"
#include "directory/directorio.h"
#include "directory/opciones_directorio.h"
#include "directory/registro_directorio.h"
#include "relay/consola.h"
#include "relay/registro_relay.h"
#include "server/firewall.h"

namespace {

using ventrik::protocolo::SalidaServidor;
using Manija = std::unique_ptr<void, decltype(&CloseHandle)>;
using ventrik::relay::escribir_linea;

}

int wmain(int cantidad, wchar_t** argumentos) {
  ventrik::endurecer_carga_de_dll();
  ventrik::activar_dep();
  ventrik::proteger_el_monton();

  if (const auto firewall = ventrik::servidor::atender_opciones_de_firewall(cantidad, argumentos, true, false)) {
    return *firewall;
  }

  unsigned long salida_sin_administrador = 0;
  switch (ventrik::volver_a_abrir_sin_administrador(GetCommandLineW(), salida_sin_administrador)) {
    case ventrik::Reapertura::reabierto:
      return static_cast<int>(salida_sin_administrador);
    case ventrik::Reapertura::fallo:
      return static_cast<int>(SalidaServidor::error);
    case ventrik::Reapertura::no_hace_falta:
      break;
  }

  const ventrik::Idioma idioma = ventrik::idioma_de_windows();
  if (!ventrik::windows_es_compatible()) {
    escribir_linea(ventrik::texto(idioma, ventrik::Clave::aviso_windows_viejo));
    return 1;
  }

  const auto texto = [idioma](ventrik::Clave clave) { return std::string(ventrik::texto(idioma, clave)); };

  ventrik::directorio::LineaDeComandos linea = ventrik::directorio::leer_linea_de_comandos(cantidad, argumentos);
  if (linea.pedido == ventrik::directorio::Pedido::uso) {
    escribir_linea(texto(ventrik::Clave::directorio_uso));
    return static_cast<int>(SalidaServidor::uso);
  }
  const ventrik::directorio::OpcionesDirectorio& opciones = linea.opciones;

  const std::wstring carpeta = opciones.carpeta.empty() ? ventrik::carpeta_de_datos(L"Directorio") : opciones.carpeta;
  if (carpeta.empty() || !ventrik::crear_carpetas(carpeta)) {
    escribir_linea(texto(ventrik::Clave::directorio_error_carpeta) + " " + ventrik::a_utf8(carpeta));
    return 1;
  }

  const ventrik::cifrado::Inicio cifrado_listo;
  if (!cifrado_listo.ok()) {
    escribir_linea(texto(ventrik::Clave::directorio_error_cifrado));
    return 1;
  }

  const ventrik::red::Inicio red_lista;
  if (!red_lista.ok()) {
    escribir_linea(texto(ventrik::Clave::directorio_error_red));
    return 1;
  }

  const Manija evento(CreateEventW(nullptr, TRUE, FALSE, ventrik::protocolo::evento_de(carpeta).c_str()),
                      &CloseHandle);
  if (!evento || GetLastError() == ERROR_ALREADY_EXISTS) {
    escribir_linea(texto(ventrik::Clave::directorio_ya_andando) + " " + ventrik::a_utf8(carpeta));
    return static_cast<int>(SalidaServidor::andando);
  }

  auto cargada = ventrik::cifrado::cargar_o_crear_identidad(carpeta, std::nullopt, false);
  if (!cargada.identidad) {
    escribir_linea(texto(ventrik::Clave::directorio_error_clave) + " " + ventrik::a_utf8(cargada.archivo));
    return 1;
  }

  auto base = ventrik::directorio::BaseDirectorio::abrir(carpeta + ventrik::directorio::kArchivoBaseDirectorio);
  if (!base) {
    escribir_linea(texto(ventrik::Clave::directorio_error_base) + " " +
                   ventrik::a_utf8(carpeta + ventrik::directorio::kArchivoBaseDirectorio));
    return 1;
  }

  ventrik::relay::ArchivoDeRegistro archivo(carpeta + ventrik::directorio::kArchivoRegistroDirectorio);
  const bool sin_consola = opciones.sin_consola;
  const auto escribir = [&archivo, sin_consola](const std::string& linea) {
    archivo.escribir(linea);
    if (!sin_consola) {
      escribir_linea(linea);
    }
  };
  ventrik::directorio::RegistroDelDirectorio registro(idioma, escribir);
  ventrik::directorio::Directorio el_directorio(*cargada.identidad, opciones, base.get(), registro);

  return ventrik::directorio::arrancar(el_directorio, opciones, carpeta, evento.get(), idioma, escribir);
}
