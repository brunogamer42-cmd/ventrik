#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include <windows.h>
#include <aclapi.h>
#include <sddl.h>

#include <mbedtls/sha256.h>

#include "common/antivirus/antivirus.h"
#include "common/archivos.h"

namespace ventrik::antivirus::falso {

constexpr std::uint64_t kAhoraMs = 1767225600000ull;

inline std::wstring carpeta_del_exe() {
  wchar_t ruta[MAX_PATH] = {};
  const DWORD largo = GetModuleFileNameW(nullptr, ruta, MAX_PATH);
  const std::wstring exe(ruta, largo);
  const std::size_t barra = exe.find_last_of(L"\\/");
  return barra == std::wstring::npos ? std::wstring() : exe.substr(0, barra);
}

inline void escribir_bytes(const std::wstring& ruta, const std::string& datos) {
  std::ofstream salida(ruta.c_str(), std::ios::binary | std::ios::trunc);
  salida.write(datos.data(), static_cast<std::streamsize>(datos.size()));
}

inline void escribir_texto(const std::wstring& ruta, const std::string& texto) { escribir_bytes(ruta, texto); }

inline std::optional<std::array<std::uint8_t, 32>> sha256_de(const std::wstring& ruta) {
  std::ifstream entrada(ruta.c_str(), std::ios::binary);
  if (!entrada) {
    return std::nullopt;
  }
  mbedtls_sha256_context ctx;
  mbedtls_sha256_init(&ctx);
  mbedtls_sha256_starts(&ctx, 0);
  std::array<char, 65536> bloque{};
  while (entrada) {
    entrada.read(bloque.data(), static_cast<std::streamsize>(bloque.size()));
    const std::streamsize leidos = entrada.gcount();
    if (leidos > 0) {
      mbedtls_sha256_update(&ctx, reinterpret_cast<const unsigned char*>(bloque.data()),
                            static_cast<std::size_t>(leidos));
    }
  }
  std::array<std::uint8_t, 32> salida{};
  mbedtls_sha256_finish(&ctx, salida.data());
  mbedtls_sha256_free(&ctx);
  return salida;
}

inline bool copiar(const std::wstring& origen, const std::wstring& destino) {
  return CopyFileW(origen.c_str(), destino.c_str(), FALSE) != 0;
}

inline void borrar_recursivo(const std::wstring& carpeta) {
  WIN32_FIND_DATAW dato{};
  const HANDLE h = FindFirstFileW((carpeta + L"\\*").c_str(), &dato);
  if (h != INVALID_HANDLE_VALUE) {
    do {
      const std::wstring nombre = dato.cFileName;
      if (nombre == L"." || nombre == L"..") {
        continue;
      }
      const std::wstring ruta = carpeta + L"\\" + nombre;
      if ((dato.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        borrar_recursivo(ruta);
      } else {
        SetFileAttributesW(ruta.c_str(), FILE_ATTRIBUTE_NORMAL);
        DeleteFileW(ruta.c_str());
      }
    } while (FindNextFileW(h, &dato) != 0);
    FindClose(h);
  }
  RemoveDirectoryW(carpeta.c_str());
}

struct CarpetaTemporal {
  std::wstring ruta;
  explicit CarpetaTemporal(const std::wstring& etiqueta) {
    std::array<wchar_t, MAX_PATH> base{};
    GetTempPathW(static_cast<DWORD>(base.size()), base.data());
    static LONG contador = 0;
    ruta = std::wstring(base.data()) + L"ventrik_av_" + etiqueta + L"_" +
           std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(InterlockedIncrement(&contador));
    crear_carpetas(ruta);
  }
  ~CarpetaTemporal() { borrar_recursivo(ruta); }
  CarpetaTemporal(const CarpetaTemporal&) = delete;
  CarpetaTemporal& operator=(const CarpetaTemporal&) = delete;
};

inline std::string cabecera_cvd(std::uint32_t version, std::uint64_t fecha_s) {
  std::string c = "ClamAV-VDB:01 Jan 2026 00-00 +0000:" + std::to_string(version) +
                  ":5000000:90:00112233445566778899aabbccddeeff:AAAA:prueba:" + std::to_string(fecha_s);
  c.resize(512, ' ');
  c.append(2048, 'x');
  return c;
}

inline void escribir_base(const std::wstring& carpeta, std::uint64_t fecha_s, std::uint32_t version = 100) {
  crear_carpetas(carpeta);
  escribir_bytes(carpeta + L"\\main.cvd", cabecera_cvd(version, fecha_s));
  escribir_bytes(carpeta + L"\\daily.cvd", cabecera_cvd(version, fecha_s));
  escribir_bytes(carpeta + L"\\bytecode.cvd", cabecera_cvd(version, fecha_s));
}

inline std::uint64_t segundos_de_ahora() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
}

struct Falso {
  CarpetaTemporal programas{L"prog"};
  CarpetaTemporal base{L"base"};
  CarpetaTemporal trabajo{L"trab"};
  std::array<HuellaFija, 2> huellas{};
  bool listo = false;

  explicit Falso(std::uint64_t fecha_de_la_base_s = kAhoraMs / 1000ull) {
    const std::wstring origen = carpeta_del_exe() + L"\\clamav_falso.exe";
    const std::wstring clamscan = programas.ruta + L"\\clamscan.exe";
    const std::wstring freshclam = programas.ruta + L"\\freshclam.exe";
    if (!copiar(origen, clamscan) || !copiar(origen, freshclam)) {
      return;
    }
    const auto h1 = sha256_de(clamscan);
    const auto h2 = sha256_de(freshclam);
    if (!h1 || !h2) {
      return;
    }
    huellas[0] = HuellaFija{L"clamscan.exe", *h1};
    huellas[1] = HuellaFija{L"freshclam.exe", *h2};
    if (fecha_de_la_base_s != 0) {
      escribir_base(base.ruta, fecha_de_la_base_s);
    }
    listo = true;
  }

  Opciones opciones() const {
    Opciones o;
    o.clamav = Programas{programas.ruta, gsl::span<const HuellaFija>(huellas.data(), huellas.size())};
    o.carpeta_base = base.ruta;
    o.carpeta_trabajo = trabajo.ruta;
    o.tiempo_de_carga = std::chrono::milliseconds(10000);
    o.tiempo_por_mib = std::chrono::milliseconds(50);
    o.espera_por_memoria = std::chrono::minutes(0);
    o.espera_por_voz = std::chrono::minutes(0);
    o.techo_de_memoria = 128ull * 1024 * 1024;
    o.minimo_firmas = 1000000;
    o.motor_esperado = "9.9.9-falso";
    return o;
  }

  Entorno entorno(std::uint64_t memoria = 8ull * 1024 * 1024 * 1024, unsigned nucleos = 4, bool voz = false) const {
    Entorno e;
    e.memoria_libre = [memoria]() { return memoria; };
    e.memoria_total = []() -> std::uint64_t { return 16ull * 1024 * 1024 * 1024; };
    e.nucleos = [nucleos]() { return nucleos; };
    e.alguien_en_la_voz = [voz]() { return voz; };
    e.ahora_ms = []() -> std::uint64_t { return kAhoraMs; };
    return e;
  }

  void modo(const std::string& m) const { escribir_texto(trabajo.ruta + L"\\ventrik_falso.txt", m); }
};

inline bool existe(const std::wstring& ruta) { return GetFileAttributesW(ruta.c_str()) != INVALID_FILE_ATTRIBUTES; }

inline std::wstring ruta_absoluta(const std::wstring& ruta) {
  wchar_t completa[MAX_PATH] = {};
  const DWORD largo = GetFullPathNameW(ruta.c_str(), MAX_PATH, completa, nullptr);
  return largo > 0 && largo < MAX_PATH ? std::wstring(completa, largo) : ruta;
}

inline std::wstring carpeta_clamav_real() { return carpeta_del_exe() + L"\\clamav"; }

inline std::wstring base_oficial() { return ruta_absoluta(carpeta_del_exe() + L"\\..\\..\\base_de_virus"); }

inline bool hay_clamav_real() {
  return existe(carpeta_clamav_real() + L"\\clamscan.exe") && existe(base_oficial() + L"\\main.cvd");
}

inline bool hay_memoria_para_analizar() {
  MEMORYSTATUSEX m{};
  m.dwLength = sizeof(m);
  return GlobalMemoryStatusEx(&m) != 0 && m.ullAvailPhys >= kMemoriaLibreParaAnalizar;
}

inline bool leible_para_contenedores(const std::wstring& carpeta) {
  PSID paquetes = nullptr;
  if (ConvertStringSidToSidW(L"S-1-15-2-1", &paquetes) == 0) {
    return false;
  }
  PACL actual = nullptr;
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  EXPLICIT_ACCESSW entrada{};
  entrada.grfAccessPermissions = FILE_GENERIC_READ | FILE_GENERIC_EXECUTE;
  entrada.grfAccessMode = GRANT_ACCESS;
  entrada.grfInheritance = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
  entrada.Trustee.TrusteeForm = TRUSTEE_IS_SID;
  entrada.Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
  entrada.Trustee.ptstrName = reinterpret_cast<LPWSTR>(paquetes);
  PACL nueva = nullptr;
  const bool bien = GetNamedSecurityInfoW(carpeta.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr,
                                          &actual, nullptr, &descriptor) == ERROR_SUCCESS &&
                    SetEntriesInAclW(1, &entrada, actual, &nueva) == ERROR_SUCCESS &&
                    SetNamedSecurityInfoW(const_cast<wchar_t*>(carpeta.c_str()), SE_FILE_OBJECT,
                                          DACL_SECURITY_INFORMATION, nullptr, nullptr, nueva, nullptr) == ERROR_SUCCESS;
  LocalFree(nueva);
  LocalFree(descriptor);
  LocalFree(paquetes);
  return bien;
}

inline bool hay_base_oficial() {
  return existe(base_oficial() + L"\\main.cvd") && existe(base_oficial() + L"\\daily.cvd") &&
         existe(base_oficial() + L"\\bytecode.cvd");
}

inline std::vector<std::uint8_t> leer_bytes(const std::wstring& ruta) {
  std::ifstream entrada(ruta.c_str(), std::ios::binary | std::ios::ate);
  if (!entrada) {
    return {};
  }
  const std::streamoff largo = entrada.tellg();
  if (largo <= 0) {
    return {};
  }
  std::vector<std::uint8_t> bytes(static_cast<std::size_t>(largo));
  entrada.seekg(0);
  entrada.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  return entrada ? bytes : std::vector<std::uint8_t>();
}

}
