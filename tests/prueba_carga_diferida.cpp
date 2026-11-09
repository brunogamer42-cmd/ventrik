#include <algorithm>
#include <string>
#include <vector>

#include <winsock2.h>
#include <windows.h>
#include <delayimp.h>
#include <iphlpapi.h>

#include <doctest/doctest.h>

namespace {

struct Carga {
  HMODULE modulo;
  DWORD excepcion;
  DWORD error;
};

Carga cargar_con_el_gancho(const char* nombre) {
  DelayLoadInfo info{};
  info.cb = sizeof(info);
  info.szDll = nombre;
  Carga carga{nullptr, 0, 0};
  __try {
    carga.modulo = reinterpret_cast<HMODULE>(__pfnDliNotifyHook2(dliNotePreLoadLibrary, &info));
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    carga.excepcion = GetExceptionCode();
  }
  carga.error = info.dwLastError;
  return carga;
}

std::wstring ruta_de(HMODULE modulo) {
  std::vector<wchar_t> ruta(32768);
  const DWORD largo = GetModuleFileNameW(modulo, ruta.data(), static_cast<DWORD>(ruta.size()));
  return largo > 0 && largo < ruta.size() ? std::wstring(ruta.data(), largo) : std::wstring();
}

std::vector<std::wstring> carpetas_de_sistema() {
  std::vector<std::wstring> carpetas;
  std::vector<wchar_t> carpeta(MAX_PATH + 1);
  UINT largo = GetSystemDirectoryW(carpeta.data(), MAX_PATH);
  if (largo > 0 && largo < MAX_PATH) {
    carpetas.emplace_back(carpeta.data(), largo);
  }
  largo = GetSystemWow64DirectoryW(carpeta.data(), MAX_PATH);
  if (largo > 0 && largo < MAX_PATH) {
    carpetas.emplace_back(carpeta.data(), largo);
  }
  return carpetas;
}

bool sale_del_sistema(HMODULE modulo) {
  const std::wstring ruta = ruta_de(modulo);
  for (const std::wstring& carpeta : carpetas_de_sistema()) {
    const std::wstring prefijo = carpeta + L"\\";
    if (ruta.size() > prefijo.size() && _wcsnicmp(ruta.c_str(), prefijo.c_str(), prefijo.size()) == 0 &&
        ruta.find(L'\\', prefijo.size()) == std::wstring::npos) {
      return true;
    }
  }
  return false;
}

std::vector<std::string> diferidas_del_exe() {
  const auto base = reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));
  const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
  const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
  const IMAGE_DATA_DIRECTORY& directorio = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT];
  std::vector<std::string> nombres;
  if (directorio.VirtualAddress == 0) {
    return nombres;
  }
  for (auto descriptor = reinterpret_cast<const ImgDelayDescr*>(base + directorio.VirtualAddress);
       descriptor->rvaDLLName != 0; ++descriptor) {
    std::string nombre(reinterpret_cast<const char*>(base + descriptor->rvaDLLName));
    for (char& letra : nombre) {
      letra = static_cast<char>(letra >= 'A' && letra <= 'Z' ? letra - 'A' + 'a' : letra);
    }
    nombres.push_back(nombre);
  }
  return nombres;
}

constexpr DWORD kNoSeCargo = 0xC06D007E;

}

TEST_CASE("carga diferida: el programa de pruebas difiere las DLL que no son de XP") {
  const std::vector<std::string> diferidas = diferidas_del_exe();
  for (const char* nombre : {"iphlpapi.dll", "ws2_32.dll", "crypt32.dll", "winmm.dll", "d3d9.dll"}) {
    INFO(nombre);
    CHECK(std::find(diferidas.begin(), diferidas.end(), nombre) != diferidas.end());
  }
  CHECK(__pfnDliNotifyHook2 != nullptr);
}

TEST_CASE("carga diferida: una DLL diferida se carga desde la carpeta de sistema") {
  ULONG cuantas = 0;
  CHECK(GetNumberOfInterfaces(&cuantas) == NO_ERROR);
  const HMODULE iphlpapi = GetModuleHandleW(L"iphlpapi.dll");
  REQUIRE(iphlpapi != nullptr);
  CHECK(sale_del_sistema(iphlpapi));
}

TEST_CASE("carga diferida: el gancho carga las DLL de Windows solo desde la carpeta de sistema") {
  for (const char* nombre : {"iphlpapi.dll", "VERSION.DLL", "ws2_32.dll", "winmm.dll"}) {
    INFO(nombre);
    const Carga carga = cargar_con_el_gancho(nombre);
    CHECK(carga.excepcion == 0);
    REQUIRE(carga.modulo != nullptr);
    CHECK(sale_del_sistema(carga.modulo));
    FreeLibrary(carga.modulo);
  }
}

TEST_CASE("carga diferida: el gancho no carga nombres con ruta ni que no son una DLL simple") {
  const std::string largo = std::string(200, 'a') + ".dll";
  for (const char* nombre : {"C:\\Windows\\System32\\version.dll", "..\\version.dll", "sub/version.dll", "c:version.dll",
                             "version", "version.exe", "", ".dll", "ver sion.dll", "version.dll.", "versi\xC3\xB3n.dll",
                             "version.dll ", "versiondll", "version_dll", "version-dll", "version.dl", largo.c_str()}) {
    INFO(nombre);
    const Carga carga = cargar_con_el_gancho(nombre);
    CHECK(carga.modulo == nullptr);
    CHECK(carga.excepcion == kNoSeCargo);
  }
  const Carga sin_nombre = cargar_con_el_gancho(nullptr);
  CHECK(sin_nombre.modulo == nullptr);
  CHECK(sin_nombre.excepcion == kNoSeCargo);
}

TEST_CASE("carga diferida: una DLL que no está en la carpeta de sistema no se busca en otro lado") {
  const Carga carga = cargar_con_el_gancho("ventrik_no_existe_en_el_sistema.dll");
  CHECK(carga.modulo == nullptr);
  CHECK(carga.excepcion == kNoSeCargo);
  CHECK(carga.error != 0);
}

TEST_CASE("carga diferida: el gancho deja pasar los demás avisos") {
  DelayLoadInfo info{};
  info.cb = sizeof(info);
  info.szDll = "version.dll";
  for (const unsigned aviso : {dliStartProcessing, dliNotePreGetProcAddress, dliNoteEndProcessing}) {
    INFO(aviso);
    CHECK(__pfnDliNotifyHook2(aviso, &info) == nullptr);
  }
}
