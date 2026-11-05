#include <array>
#include <atomic>
#include <string>
#include <thread>
#include <vector>

#include <windows.h>
#include <aclapi.h>
#include <sddl.h>

#include "antivirus_falso.h"
#include "common/antivirus/caja.h"
#include "common/antivirus/escritorio_de_la_caja.h"
#include "common/proceso.h"

#include <doctest/doctest.h>

namespace ventrik::antivirus {
namespace {

using namespace falso;

std::wstring nombre_de_objeto(HANDLE objeto) {
  std::array<wchar_t, 256> nombre{};
  DWORD necesarios = 0;
  if (GetUserObjectInformationW(objeto, UOI_NAME, nombre.data(), static_cast<DWORD>(sizeof(nombre)), &necesarios) ==
      0) {
    return std::wstring();
  }
  nombre.back() = L'\0';
  return nombre.data();
}

bool hay_contenedores() {
  const HMODULE userenv = LoadLibraryW(L"userenv.dll");
  return userenv != nullptr && GetProcAddress(userenv, "CreateAppContainerProfile") != nullptr;
}

DWORD permiso_en(HANDLE estacion, const wchar_t* sid_texto) {
  PSID sid = nullptr;
  if (ConvertStringSidToSidW(sid_texto, &sid) == 0) {
    return 0;
  }
  PACL dacl = nullptr;
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  DWORD permiso = 0;
  if (GetSecurityInfo(estacion, SE_WINDOW_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &dacl, nullptr,
                      &descriptor) == ERROR_SUCCESS &&
      dacl != nullptr) {
    for (DWORD i = 0; i < dacl->AceCount; ++i) {
      void* entrada = nullptr;
      if (GetAce(dacl, i, &entrada) == 0) {
        continue;
      }
      const ACE_HEADER* cabecera = static_cast<const ACE_HEADER*>(entrada);
      if (cabecera->AceType != ACCESS_ALLOWED_ACE_TYPE || (cabecera->AceFlags & INHERIT_ONLY_ACE) != 0) {
        continue;
      }
      ACCESS_ALLOWED_ACE* permitida = static_cast<ACCESS_ALLOWED_ACE*>(entrada);
      if (EqualSid(&permitida->SidStart, sid) != 0) {
        permiso |= permitida->Mask;
      }
    }
  }
  LocalFree(descriptor);
  LocalFree(sid);
  return permiso;
}

void permiso_justo(HANDLE estacion, const wchar_t* sid_texto) {
  CAPTURE(std::wstring(sid_texto));
  const DWORD permiso = permiso_en(estacion, sid_texto);
  CAPTURE(permiso);
  CHECK((permiso & static_cast<DWORD>(WINSTA_ALL_ACCESS)) == static_cast<DWORD>(WINSTA_ALL_ACCESS));
  CHECK((permiso & static_cast<DWORD>(WRITE_DAC | WRITE_OWNER | DELETE | GENERIC_ALL)) == 0u);
}

TEST_CASE("el escritorio de la caja va en una estacion de ventanas propia y deja la del proceso como estaba") {
  const HWINSTA antes = GetProcessWindowStation();
  const std::wstring nombre_antes = nombre_de_objeto(antes);
  REQUIRE_FALSE(nombre_antes.empty());
  {
    EscritorioDeLaCaja escritorio(hay_contenedores(), !es_windows_xp());
    const EscritorioDeLaCaja& constante = escritorio;
    REQUIRE(constante.listo());
    REQUIRE(escritorio.nombre() != nullptr);
    const std::wstring nombre = escritorio.nombre();
    CAPTURE(nombre);
    const std::size_t barra = nombre.find(L'\\');
    REQUIRE(barra != std::wstring::npos);
    REQUIRE(barra > 0);
    CHECK(nombre.find(L'\\', barra + 1) == std::wstring::npos);
    CHECK(_wcsicmp(nombre.substr(0, barra).c_str(), nombre_antes.c_str()) != 0);
    CHECK(_wcsicmp(nombre.substr(0, barra).c_str(), L"WinSta0") != 0);
    CHECK(nombre.compare(barra + 1, 11, L"VentrikCaja") == 0);
    CHECK(nombre.size() > barra + 12);
    CHECK(GetProcessWindowStation() == antes);
    CHECK(nombre_de_objeto(GetProcessWindowStation()) == nombre_antes);
    const HWINSTA estacion = OpenWindowStationW(nombre.substr(0, barra).c_str(), FALSE, READ_CONTROL);
    REQUIRE(estacion != nullptr);
    permiso_justo(estacion, L"S-1-1-0");
    if (hay_contenedores()) {
      permiso_justo(estacion, L"S-1-15-2-1");
    }
    CloseWindowStation(estacion);
    EscritorioDeLaCaja otro(hay_contenedores(), !es_windows_xp());
    REQUIRE(otro.listo());
    CHECK(std::wstring(otro.nombre()) != nombre);
  }
  CHECK(GetProcessWindowStation() == antes);
  CHECK(nombre_de_objeto(GetProcessWindowStation()) == nombre_antes);
}

TEST_CASE("varias cajas a la vez arrancan cada una en su escritorio fuera de la estacion del usuario") {
  CarpetaTemporal programa(L"estacion_prog");
  CarpetaTemporal permitida(L"estacion_si");
  REQUIRE(copiar(carpeta_del_exe() + L"\\clamav_falso.exe", programa.ruta + L"\\escritorio.exe"));
  const HWINSTA antes = GetProcessWindowStation();
  const std::wstring nombre_antes = nombre_de_objeto(antes);
  constexpr int kCajas = 4;
  std::array<ResultadoDeCaja, kCajas> resultados{};
  std::vector<std::thread> hilos;
  for (int i = 0; i < kCajas; ++i) {
    hilos.emplace_back([&, i]() {
      PedidoDeCaja p;
      p.programa = programa.ruta + L"\\escritorio.exe";
      p.carpeta_de_trabajo = programa.ruta;
      p.carpeta_escribible = permitida.ruta;
      resultados[static_cast<std::size_t>(i)] = correr_en_caja(p);
    });
  }
  for (auto& hilo : hilos) {
    hilo.join();
  }
  for (const ResultadoDeCaja& r : resultados) {
    CAPTURE(r.salida);
    CHECK(r.fin == FinDeCaja::termino);
    CHECK(r.salida.find("en VentrikCaja") != std::string::npos);
    CHECK(r.salida.find("\nestacion ") != std::string::npos);
    CHECK(r.salida.find("\nestacion \n") == std::string::npos);
    CHECK(r.salida.find("\nestacion WinSta0") == std::string::npos);
    CHECK(r.salida.find("\nestacion winsta0") == std::string::npos);
    CHECK(r.salida.find("\ndefault negado") != std::string::npos);
  }
  CHECK(GetProcessWindowStation() == antes);
  CHECK(nombre_de_objeto(GetProcessWindowStation()) == nombre_antes);
}

TEST_CASE("si la estacion sin nombre ya existe sin permiso para Todos, la caja le suma el suyo y arranca igual") {
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  REQUIRE(ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:(A;;GA;;;SY)(A;;GA;;;IU)", SDDL_REVISION_1,
                                                               &descriptor, nullptr) != 0);
  SECURITY_ATTRIBUTES atributos{};
  atributos.nLength = sizeof(atributos);
  atributos.lpSecurityDescriptor = descriptor;
  const HWINSTA ajena = CreateWindowStationW(nullptr, 0, READ_CONTROL, &atributos);
  LocalFree(descriptor);
  REQUIRE(ajena != nullptr);
  CarpetaTemporal programa(L"ajena_prog");
  CarpetaTemporal permitida(L"ajena_si");
  REQUIRE(copiar(carpeta_del_exe() + L"\\clamav_falso.exe", programa.ruta + L"\\escritorio.exe"));
  PedidoDeCaja p;
  p.programa = programa.ruta + L"\\escritorio.exe";
  p.carpeta_de_trabajo = programa.ruta;
  p.carpeta_escribible = permitida.ruta;
  const ResultadoDeCaja r = correr_en_caja(p);
  CAPTURE(r.salida);
  CHECK(r.fin == FinDeCaja::termino);
  CHECK(r.salida.find("en VentrikCaja") != std::string::npos);
  CHECK(r.salida.find("\nestacion ") != std::string::npos);
  permiso_justo(ajena, L"S-1-1-0");
  if (hay_contenedores()) {
    permiso_justo(ajena, L"S-1-15-2-1");
  }
  CloseWindowStation(ajena);
}

}
}
