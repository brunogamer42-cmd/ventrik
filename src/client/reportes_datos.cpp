#include "client/reportes.h"
#include "common/protocol/lista_del_servidor.h"
#include "common/red/red.h"
#include "common/utf.h"
#include "common/version.h"
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>

namespace ventrik::cliente {

namespace {

using LeerVersion = LONG(WINAPI*)(OSVERSIONINFOW*);
using EsWow64 = BOOL(WINAPI*)(HANDLE, PBOOL);

std::string solo_ascii_visible(std::wstring_view texto) {
  std::string resultado;
  bool en_espacio = true;
  for (wchar_t c : texto) {
    if (c >= 0x20 && c <= 0x7E) {
      if (c != L' ' || !en_espacio) {
        resultado.push_back(static_cast<char>(c));
      }
      en_espacio = c == L' ';
    }
  }
  if (!resultado.empty() && resultado.back() == ' ') {
    resultado.pop_back();
  }
  return resultado;
}

std::string procesador() {
  HKEY clave = nullptr;
  if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0,
                    KEY_READ, &clave) != ERROR_SUCCESS) {
    return "?";
  }
  wchar_t buffer[256] = {};
  DWORD bytes = static_cast<DWORD>(sizeof(buffer) - sizeof(wchar_t));
  DWORD tipo = 0;
  const LSTATUS resultado = RegQueryValueExW(clave, L"ProcessorNameString", nullptr, &tipo,
                                             reinterpret_cast<LPBYTE>(buffer), &bytes);
  RegCloseKey(clave);
  if (resultado != ERROR_SUCCESS || tipo != REG_SZ) {
    return "?";
  }
  const std::size_t caracteres = static_cast<std::size_t>(bytes) / sizeof(wchar_t);
  std::size_t largo = caracteres;
  for (std::size_t i = 0; i < caracteres; ++i) {
    if (buffer[i] == L'\0') {
      largo = i;
      break;
    }
  }
  const std::string visible = solo_ascii_visible(std::wstring_view(buffer, largo));
  return visible.empty() ? "?" : visible;
}

std::string sistema_operativo() {
  const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
  const auto leer = ntdll != nullptr
                        ? reinterpret_cast<LeerVersion>(GetProcAddress(ntdll, "RtlGetVersion"))
                        : nullptr;
  OSVERSIONINFOW version{};
  version.dwOSVersionInfoSize = sizeof(version);
  if (leer == nullptr || leer(&version) != 0) {
    return "?";
  }
  std::string texto = std::to_string(version.dwMajorVersion) + "." +
                      std::to_string(version.dwMinorVersion) + "." +
                      std::to_string(version.dwBuildNumber);
  if (version.szCSDVersion[0] != L'\0') {
    texto += " " + a_utf8(std::wstring_view(version.szCSDVersion));
  }
  texto += " ";
#if defined(VENTRIK_CLASICA)
  const HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll");
  const auto es_wow64 = kernel32 != nullptr
                            ? reinterpret_cast<EsWow64>(GetProcAddress(kernel32, "IsWow64Process"))
                            : nullptr;
  BOOL es64 = FALSE;
  if (es_wow64 != nullptr && es_wow64(GetCurrentProcess(), &es64) != 0 && es64 != 0) {
    texto += "64 bits";
  } else {
    texto += "32 bits";
  }
#else
  texto += "64 bits";
#endif
  return texto;
}

}

protocolo::DatosTecnicos datos_tecnicos(std::string registro) {
  protocolo::DatosTecnicos datos;

  datos.version = kVersionPrograma;

#if defined(VENTRIK_CLASICA)
  datos.compilacion = protocolo::Compilacion::clasica;
#else
  datos.compilacion = protocolo::Compilacion::moderna;
#endif

  datos.windows = sacar_invisibles(sistema_operativo(), false, protocolo::kMaximoBytesDatoTecnico);
  datos.procesador = sacar_invisibles(procesador(), false, protocolo::kMaximoBytesDatoTecnico);

  MEMORYSTATUSEX estado{};
  estado.dwLength = sizeof(estado);
  if (GlobalMemoryStatusEx(&estado) != 0) {
    const std::uint64_t memoria_mb = estado.ullTotalPhys / (1024ULL * 1024ULL);
    datos.memoria_mb =
        static_cast<std::uint32_t>(std::min<std::uint64_t>(memoria_mb, protocolo::kMaximoMemoriaMb));
  } else {
    datos.memoria_mb = 0;
  }

  datos.registro = registro;
  return datos;
}

std::optional<protocolo::RelayConocido> buzon_de_reportes(bool oficial_local) {
  auto oficial = protocolo::directorio_oficial();
  if (!oficial.has_value()) {
    return std::nullopt;
  }

  if (!oficial_local) {
    return oficial;
  }

  protocolo::RelayConocido local = *oficial;
  local.camino.tipo = protocolo::TipoDeCamino::ipv4;
  local.camino.direccion = red::Direccion{0x7F000001u, red::kPuertoDirectorio};
  local.camino.nombre.clear();
  return local;
}

}
