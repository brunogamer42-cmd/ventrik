#include "common/carpeta_de_archivos.h"

#include <array>
#include <cwchar>
#include <string>

#include <windows.h>

#include "common/archivos.h"
#include "server/almacen.h"

namespace ventrik {
namespace {
constexpr std::array<const wchar_t*, 3> kVariablesDeOneDrive = {L"OneDrive", L"OneDriveConsumer", L"OneDriveCommercial"};

void sin_barras_finales(std::wstring& ruta) {
  while (!ruta.empty() && (ruta.back() == L'\\' || ruta.back() == L'/')) {
    ruta.pop_back();
  }
}

}

RevisionDeCarpeta revisar_carpeta(const std::wstring& carpeta) {
  RevisionDeCarpeta r;
  const std::wstring completa = carpeta.empty() ? std::wstring() : ruta_completa(carpeta + L"\\");
  if (completa.size() >= 2 && completa[0] == L'\\' && completa[1] == L'\\') {
    r.ruta = completa;
    r.de_red = true;
    return r;
  }
  r.ruta = completa;
  sin_barras_finales(r.ruta);
  if (r.ruta.size() < 2 || r.ruta[1] != L':') {
    return r;
  }
  const wchar_t primera = r.ruta[0];
  if (!((primera >= L'A' && primera <= L'Z') || (primera >= L'a' && primera <= L'z'))) {
    return r;
  }
  const std::wstring raiz = r.ruta.substr(0, 2) + L"\\";
  const UINT tipo = GetDriveTypeW(raiz.c_str());
  if (tipo == DRIVE_REMOTE) {
    r.de_red = true;
    return r;
  }
  r.pendrive = tipo == DRIVE_REMOVABLE;
  const DWORD atributos = GetFileAttributesW((r.ruta + L"\\").c_str());
  r.existe = atributos != INVALID_FILE_ATTRIBUTES && (atributos & FILE_ATTRIBUTE_DIRECTORY) != 0;
  if (!r.existe) {
    return r;
  }
  DWORD banderas = 0;
  r.sin_ntfs = GetVolumeInformationW(raiz.c_str(), nullptr, 0, nullptr, nullptr, &banderas, nullptr, 0) == 0 ||
               (banderas & FS_PERSISTENT_ACLS) == 0;
  r.ocupada = GetFileAttributesW((r.ruta + servidor::kSubcarpetaArchivos).c_str()) != INVALID_FILE_ATTRIBUTES;
  for (const wchar_t* nombre : kVariablesDeOneDrive) {
    std::wstring buffer(32768, L'\0');
    const DWORD largo = GetEnvironmentVariableW(nombre, &buffer[0], static_cast<DWORD>(buffer.size()));
    if (largo == 0 || largo >= buffer.size()) {
      continue;
    }
    buffer.resize(largo);
    std::wstring base = ruta_completa(buffer);
    sin_barras_finales(base);
    if (base.size() >= 2 && r.ruta.size() >= base.size() &&
        _wcsnicmp(r.ruta.c_str(), base.c_str(), base.size()) == 0 &&
        (r.ruta.size() == base.size() || r.ruta[base.size()] == L'\\')) {
      r.onedrive = true;
    }
  }
  return r;
}

}
