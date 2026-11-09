#include <string_view>
#include <type_traits>
#include <vector>

#include <windows.h>

#include "common/sin_administrador.h"
#include <doctest/doctest.h>

namespace {

bool administrador_segun_los_grupos() {
  HANDLE token = nullptr;
  REQUIRE(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token));
  DWORD largo = 0;
  GetTokenInformation(token, TokenGroups, nullptr, 0, &largo);
  std::vector<unsigned char> datos(largo);
  const BOOL leido = GetTokenInformation(token, TokenGroups, datos.data(), largo, &largo);
  CloseHandle(token);
  REQUIRE(leido);
  SID_IDENTIFIER_AUTHORITY autoridad = SECURITY_NT_AUTHORITY;
  PSID administradores = nullptr;
  REQUIRE(AllocateAndInitializeSid(&autoridad, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0,
                                   0, &administradores));
  const auto grupos = reinterpret_cast<const TOKEN_GROUPS*>(datos.data());
  bool activo = false;
  for (DWORD i = 0; i < grupos->GroupCount; ++i) {
    const SID_AND_ATTRIBUTES& grupo = grupos->Groups[i];
    if (EqualSid(grupo.Sid, administradores) && (grupo.Attributes & SE_GROUP_ENABLED) != 0 &&
        (grupo.Attributes & SE_GROUP_USE_FOR_DENY_ONLY) == 0) {
      activo = true;
    }
  }
  FreeSid(administradores);
  return activo;
}

}

TEST_CASE("sin administrador: las firmas y la opción son las del contrato") {
  static_assert(std::is_same<decltype(&ventrik::es_administrador), bool (*)()>::value, "es_administrador");
  static_assert(std::is_same<decltype(&ventrik::volver_a_abrir_sin_administrador),
                             ventrik::Reapertura (*)(const wchar_t*, unsigned long&)>::value,
                "volver_a_abrir_sin_administrador");
  CHECK(std::wstring_view(ventrik::kOpcionSinAdministrador) == L"--sin-administrador");
  CHECK(ventrik::Reapertura::no_hace_falta != ventrik::Reapertura::reabierto);
  CHECK(ventrik::Reapertura::reabierto != ventrik::Reapertura::fallo);
}

TEST_CASE("sin administrador: es_administrador coincide con IsUserAnAdmin y con los grupos del permiso") {
  const bool administrador = ventrik::es_administrador();
  CHECK(administrador == administrador_segun_los_grupos());
  using FuncionAdministrador = BOOL(WINAPI*)();
  const HMODULE shell32 = LoadLibraryW(L"shell32.dll");
  REQUIRE(shell32 != nullptr);
  auto es_admin = reinterpret_cast<FuncionAdministrador>(GetProcAddress(shell32, "IsUserAnAdmin"));
  if (es_admin == nullptr) {
    es_admin = reinterpret_cast<FuncionAdministrador>(GetProcAddress(shell32, MAKEINTRESOURCEA(680)));
  }
  REQUIRE(es_admin != nullptr);
  CHECK(administrador == (es_admin() != FALSE));
  FreeLibrary(shell32);
}

TEST_CASE("sin administrador: sin ser administrador no hace falta volver a abrirse") {
  if (ventrik::es_administrador()) {
    MESSAGE("Las pruebas corren como administrador: se saltea para no volver a abrir el programa de pruebas");
    return;
  }
  for (const wchar_t* linea : {static_cast<const wchar_t*>(GetCommandLineW()), L"", L"ventrik_servidor.exe",
                               L"ventrik_servidor.exe --sin-administrador",
                               L"\"C:\\a b\\ventrik_relay.exe\" --firewall 40000"}) {
    unsigned long salida = 1234;
    CHECK(ventrik::volver_a_abrir_sin_administrador(linea, salida) == ventrik::Reapertura::no_hace_falta);
    CHECK(salida == 1234ul);
  }
}

TEST_CASE("sin administrador: sin línea de comandos no sigue") {
  unsigned long salida = 1234;
  CHECK(ventrik::volver_a_abrir_sin_administrador(nullptr, salida) == ventrik::Reapertura::fallo);
  CHECK(salida == 1234ul);
}
