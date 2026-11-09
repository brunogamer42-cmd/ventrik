#include <cstdint>
#include <string>
#include <string_view>

#include <windows.h>

#include "common/proceso.h"
#include "common/protocol/hostear.h"
#include "common/sin_administrador.h"
#include "common/textos.h"
#include "common/utf.h"
#include "server/firewall.h"

namespace {

using ventrik::protocolo::SalidaServidor;

bool leer_puerto(std::wstring_view texto, std::uint16_t& puerto) {
  std::uint32_t valor = 0;
  if (texto.empty() || texto.size() > 5 || texto.front() == L'0') {
    return false;
  }
  for (const wchar_t letra : texto) {
    if (letra < L'0' || letra > L'9') {
      return false;
    }
    valor = valor * 10 + static_cast<std::uint32_t>(letra - L'0');
  }
  if (valor > 65535) {
    return false;
  }
  puerto = static_cast<std::uint16_t>(valor);
  return true;
}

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

  if (cantidad == 3 && std::wstring_view(argumentos[1]) == L"--firewall") {
    std::uint16_t puerto_del_firewall = 0;
    if (!leer_puerto(argumentos[2], puerto_del_firewall) || puerto_del_firewall < 1024) {
      return static_cast<int>(SalidaServidor::uso);
    }
    return ventrik::servidor::abrir_en_el_firewall(puerto_del_firewall);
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

  escribir_linea(ventrik::texto(idioma, ventrik::Clave::relay_uso));
  return static_cast<int>(SalidaServidor::uso);
}
