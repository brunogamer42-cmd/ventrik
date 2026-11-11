#include "relay/relay.h"

#include <windows.h>

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "common/archivos.h"
#include "common/cifrado/identidad.h"
#include "common/cifrado/inicio.h"
#include "common/proceso.h"
#include "common/protocol/hostear.h"
#include "common/red/red.h"
#include "common/sin_administrador.h"
#include "common/textos.h"
#include "common/utf.h"
#include "relay/arranque.h"
#include "relay/opciones.h"
#include "relay/registro_relay.h"
#include "server/firewall.h"

namespace {

using ventrik::protocolo::SalidaServidor;
using Manija = std::unique_ptr<void, decltype(&CloseHandle)>;

void escribir_linea(std::string_view texto) {
  const HANDLE salida = GetStdHandle(STD_OUTPUT_HANDLE);
  DWORD modo = 0;
  DWORD escritos = 0;
  if (GetConsoleMode(salida, &modo) != 0) {
    const std::wstring ancho = ventrik::a_utf16(texto) + L"\r\n";
    WriteConsoleW(salida, ancho.data(), static_cast<DWORD>(ancho.size()), &escritos, nullptr);
  } else {
    const std::string linea = std::string(texto) + "\r\n";
    WriteFile(salida, linea.data(), static_cast<DWORD>(linea.size()), &escritos, nullptr);
  }
}

}

int wmain(int cantidad, wchar_t** argumentos) {
  ventrik::endurecer_carga_de_dll();
  ventrik::activar_dep();
  ventrik::proteger_el_monton();

  if (const auto firewall = ventrik::servidor::atender_opciones_de_firewall(cantidad, argumentos, true)) {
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

  ventrik::relay::LineaDeComandos linea = ventrik::relay::leer_linea_de_comandos(cantidad, argumentos);
  if (linea.pedido == ventrik::relay::Pedido::uso) {
    escribir_linea(texto(ventrik::Clave::relay_uso));
    return static_cast<int>(SalidaServidor::uso);
  }
  const ventrik::relay::OpcionesRelay& opciones = linea.opciones;

  const std::wstring carpeta = opciones.carpeta.empty() ? ventrik::carpeta_de_datos(L"Relay") : opciones.carpeta;
  if (carpeta.empty() || !ventrik::crear_carpetas(carpeta)) {
    escribir_linea(texto(ventrik::Clave::relay_error_carpeta) + " " + ventrik::a_utf8(carpeta));
    return 1;
  }

  const ventrik::cifrado::Inicio cifrado_listo;
  if (!cifrado_listo.ok()) {
    escribir_linea(texto(ventrik::Clave::relay_error_cifrado));
    return 1;
  }

  const ventrik::red::Inicio red_lista;
  if (!red_lista.ok()) {
    escribir_linea(texto(ventrik::Clave::relay_error_red));
    return 1;
  }

  const Manija evento(CreateEventW(nullptr, TRUE, FALSE, ventrik::protocolo::evento_de(carpeta).c_str()),
                      &CloseHandle);
  if (!evento || GetLastError() == ERROR_ALREADY_EXISTS) {
    escribir_linea(texto(ventrik::Clave::relay_ya_andando) + " " + ventrik::a_utf8(carpeta));
    return static_cast<int>(SalidaServidor::andando);
  }

  auto cargada = ventrik::cifrado::cargar_o_crear_identidad(carpeta, std::nullopt, false);
  if (!cargada.identidad) {
    escribir_linea(texto(ventrik::Clave::relay_error_clave) + " " + ventrik::a_utf8(cargada.archivo));
    return 1;
  }

  ventrik::relay::ArchivoDeRegistro archivo(carpeta + ventrik::protocolo::kArchivoRegistro);
  const bool sin_consola = opciones.sin_consola;
  const auto escribir = [&archivo, sin_consola](const std::string& linea) {
    archivo.escribir(linea);
    if (!sin_consola) {
      escribir_linea(linea);
    }
  };
  ventrik::relay::RegistroDelRelay registro(idioma, escribir);
  ventrik::relay::Relay el_relay(*cargada.identidad, opciones, registro);

  return ventrik::relay::arrancar(el_relay, opciones, carpeta, evento.get(), idioma, escribir);
}

