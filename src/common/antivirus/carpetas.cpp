#include "common/antivirus/antivirus.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

struct IUnknown;

#include <windows.h>
#include <shlobj.h>

#include <mbedtls/sha256.h>

namespace ventrik::antivirus {
namespace {

bool solo_ascii(const std::wstring& s) {
  return std::all_of(s.begin(), s.end(), [](wchar_t c) { return c >= 0x20 && c <= 0x7E; });
}

struct GuardiaDeArchivo {
  HANDLE h;
  explicit GuardiaDeArchivo(HANDLE manija) : h(manija) {}
  ~GuardiaDeArchivo() {
    if (h != INVALID_HANDLE_VALUE) {
      CloseHandle(h);
    }
  }
  GuardiaDeArchivo(const GuardiaDeArchivo&) = delete;
  GuardiaDeArchivo& operator=(const GuardiaDeArchivo&) = delete;
};

std::optional<std::array<std::uint8_t, 32>> sha256_de_archivo(const std::wstring& ruta) {
  const GuardiaDeArchivo guardia(
      CreateFileW(ruta.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
  if (guardia.h == INVALID_HANDLE_VALUE) {
    return std::nullopt;
  }
  mbedtls_sha256_context ctx;
  mbedtls_sha256_init(&ctx);
  if (mbedtls_sha256_starts(&ctx, 0) != 0) {
    mbedtls_sha256_free(&ctx);
    return std::nullopt;
  }
  std::vector<std::uint8_t> bloque(65536);
  for (;;) {
    DWORD leidos = 0;
    if (ReadFile(guardia.h, bloque.data(), static_cast<DWORD>(bloque.size()), &leidos, nullptr) == 0) {
      mbedtls_sha256_free(&ctx);
      return std::nullopt;
    }
    if (leidos == 0) {
      break;
    }
    if (mbedtls_sha256_update(&ctx, bloque.data(), leidos) != 0) {
      mbedtls_sha256_free(&ctx);
      return std::nullopt;
    }
  }
  std::array<std::uint8_t, 32> salida{};
  const int bien = mbedtls_sha256_finish(&ctx, salida.data());
  mbedtls_sha256_free(&ctx);
  if (bien != 0) {
    return std::nullopt;
  }
  return salida;
}

void listar_archivos(const std::wstring& carpeta, const std::wstring& prefijo, std::vector<std::wstring>& encontrados,
                     int profundidad) {
  if (profundidad > 8) {
    return;
  }
  WIN32_FIND_DATAW dato{};
  const HANDLE h = FindFirstFileW((carpeta + L"\\*").c_str(), &dato);
  if (h == INVALID_HANDLE_VALUE) {
    return;
  }
  do {
    const std::wstring nombre = dato.cFileName;
    if (nombre == L"." || nombre == L"..") {
      continue;
    }
    const std::wstring rel = prefijo.empty() ? nombre : prefijo + L"\\" + nombre;
    if ((dato.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
      listar_archivos(carpeta + L"\\" + nombre, rel, encontrados, profundidad + 1);
    } else {
      encontrados.push_back(rel);
    }
  } while (FindNextFileW(h, &dato) != 0);
  FindClose(h);
}

}

std::wstring carpeta_de_programas(const wchar_t* subcarpeta) {
  wchar_t ruta[MAX_PATH] = {};
  const DWORD largo = GetModuleFileNameW(nullptr, ruta, MAX_PATH);
  if (largo == 0 || largo >= MAX_PATH) {
    return std::wstring();
  }
  const std::wstring exe(ruta, largo);
  const std::size_t barra = exe.find_last_of(L"\\/");
  if (barra == std::wstring::npos) {
    return std::wstring();
  }
  return exe.substr(0, barra) + L"\\" + subcarpeta;
}

std::wstring carpeta_base_de_la_pc() {
  wchar_t local[MAX_PATH] = {};
  if (SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA | CSIDL_FLAG_CREATE, nullptr, SHGFP_TYPE_CURRENT, local) != S_OK) {
    return std::wstring();
  }
  return std::wstring(local) + L"\\Ventrik\\ClamAV\\base";
}

Problema comprobar_programas(const Programas& programas) {
  if (programas.carpeta.empty() || programas.huellas.empty()) {
    return Problema::falta;
  }
  const DWORD attr = GetFileAttributesW(programas.carpeta.c_str());
  if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY) == 0) {
    return Problema::falta;
  }
  std::vector<std::wstring> encontrados;
  listar_archivos(programas.carpeta, L"", encontrados, 0);
  for (const HuellaFija& h : programas.huellas) {
    const std::wstring nombre(h.nombre);
    const std::wstring ruta = programas.carpeta + L"\\" + nombre;
    const DWORD a = GetFileAttributesW(ruta.c_str());
    if (a == INVALID_FILE_ATTRIBUTES || (a & FILE_ATTRIBUTE_DIRECTORY) != 0) {
      return Problema::falta;
    }
    const auto sha = sha256_de_archivo(ruta);
    if (!sha) {
      return Problema::falta;
    }
    if (*sha != h.sha256) {
      return Problema::huella_distinta;
    }
  }
  for (const std::wstring& archivo : encontrados) {
    bool esta = false;
    for (const HuellaFija& h : programas.huellas) {
      if (std::wstring(h.nombre) == archivo) {
        esta = true;
        break;
      }
    }
    if (!esta) {
      return Problema::sobra_archivo;
    }
  }
  return Problema::ninguno;
}

std::optional<CabeceraCvd> leer_cabecera_de_archivo(const std::wstring& ruta) {
  const GuardiaDeArchivo guardia(
      CreateFileW(ruta.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
  if (guardia.h == INVALID_HANDLE_VALUE) {
    return std::nullopt;
  }
  std::array<std::uint8_t, kBytesCabeceraCvd> cabecera{};
  DWORD leidos = 0;
  if (ReadFile(guardia.h, cabecera.data(), static_cast<DWORD>(cabecera.size()), &leidos, nullptr) == 0 ||
      leidos != static_cast<DWORD>(cabecera.size())) {
    return std::nullopt;
  }
  return leer_cabecera_cvd(gsl::span<const std::uint8_t>(cabecera.data(), cabecera.size()));
}

std::wstring ruta_en_ascii(const std::wstring& ruta) {
  if (solo_ascii(ruta)) {
    return ruta;
  }
  wchar_t corto[MAX_PATH] = {};
  const DWORD largo = GetShortPathNameW(ruta.c_str(), corto, MAX_PATH);
  if (largo > 0 && largo < MAX_PATH) {
    const std::wstring r(corto, largo);
    if (solo_ascii(r)) {
      return r;
    }
  }
  return std::wstring();
}

}
