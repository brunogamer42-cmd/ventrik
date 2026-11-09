#include <cstddef>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <windows.h>
#include <shellapi.h>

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

namespace {

std::vector<std::wstring> argumentos_de(const std::wstring& linea) {
  int cantidad = 0;
  wchar_t** lista = CommandLineToArgvW(linea.c_str(), &cantidad);
  REQUIRE(lista != nullptr);
  std::vector<std::wstring> salida(lista, lista + cantidad);
  LocalFree(lista);
  return salida;
}

}

TEST_CASE("sin administrador: la opción va justo después del nombre del programa") {
  const std::vector<std::pair<std::wstring, std::wstring>> comunes = {
      {L"ventrik_servidor.exe", L"ventrik_servidor.exe --sin-administrador"},
      {L"ventrik_servidor.exe --crear", L"ventrik_servidor.exe --sin-administrador --crear"},
      {L"\"C:\\a b\\ventrik_relay.exe\" --firewall 40000",
       L"\"C:\\a b\\ventrik_relay.exe\" --sin-administrador --firewall 40000"},
      {L"\"C:\\a b\\ventrik_relay.exe\"", L"\"C:\\a b\\ventrik_relay.exe\" --sin-administrador"},
      {L"ventrik_servidor.exe \"sin cerrar", L"ventrik_servidor.exe --sin-administrador \"sin cerrar"},
      {L"ventrik_servidor.exe --base", L"ventrik_servidor.exe --sin-administrador --base"},
      {L"ventrik_servidor.exe --base \"C:\\x y\\\"", L"ventrik_servidor.exe --sin-administrador --base \"C:\\x y\\\""},
      {L"a.exe\t--x", L"a.exe --sin-administrador\t--x"},
      {L"a.exe  dos  espacios ", L"a.exe --sin-administrador  dos  espacios "},
  };
  for (std::size_t i = 0; i < comunes.size(); ++i) {
    CAPTURE(i);
    const std::wstring armada = ventrik::linea_sin_administrador(comunes[i].first);
    CHECK(armada == comunes[i].second);
    const std::vector<std::wstring> antes = argumentos_de(comunes[i].first);
    const std::vector<std::wstring> despues = argumentos_de(armada);
    REQUIRE(despues.size() == antes.size() + 1);
    CHECK(despues[0] == antes[0]);
    CHECK(despues[1] == ventrik::kOpcionSinAdministrador);
    for (std::size_t j = 1; j < antes.size(); ++j) {
      CHECK(despues[j + 1] == antes[j]);
    }
  }

  const std::vector<std::pair<std::wstring, std::wstring>> raras = {
      {L"\"C:\\a b\"\\x.exe arg", L"\"C:\\a b\"\\x.exe --sin-administrador arg"},
      {L"C:\\a\"b c\"\\x.exe arg", L"C:\\a\"b c\"\\x.exe --sin-administrador arg"},
      {L"\"\" arg", L"\"\" --sin-administrador arg"},
  };
  for (std::size_t i = 0; i < raras.size(); ++i) {
    CAPTURE(i);
    CHECK(ventrik::linea_sin_administrador(raras[i].first) == raras[i].second);
  }

  for (const wchar_t* mala : {L"", L" a.exe", L"\ta.exe", L"\"C:\\a b\\x.exe --crear", L"\"", L"a\"b c"}) {
    CHECK(ventrik::linea_sin_administrador(mala).empty());
  }

  const std::wstring justa = L"a.exe " + std::wstring(32740, L'x');
  const std::wstring armada_justa = ventrik::linea_sin_administrador(justa);
  CHECK(armada_justa.size() == 32766);
  CHECK(armada_justa.compare(0, 26, L"a.exe --sin-administrador ") == 0);
  CHECK(ventrik::linea_sin_administrador(justa + L"x").empty());
}
