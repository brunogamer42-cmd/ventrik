#include <string>
#include <vector>

#include <doctest/doctest.h>
#include <windows.h>

#include "client/arranque.h"

TEST_CASE("Abrir Ventrik al iniciar Windows escribe y borra su entrada en el registro del usuario") {
  const std::wstring clave = L"Software\\Ventrik\\PruebaDeArranque";
  CHECK_FALSE(ventrik::cliente::arranca_con_windows(clave));
  REQUIRE(ventrik::cliente::arrancar_con_windows(true, clave));
  CHECK(ventrik::cliente::arranca_con_windows(clave));
  REQUIRE(ventrik::cliente::arrancar_con_windows(false, clave));
  CHECK_FALSE(ventrik::cliente::arranca_con_windows(clave));
  CHECK(ventrik::cliente::arrancar_con_windows(false, clave));
  RegDeleteKeyW(HKEY_CURRENT_USER, clave.c_str());
  RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\Ventrik");
}

TEST_CASE("La clave de los enlaces ventrik:// es la del usuario") {
  CHECK(std::wstring(ventrik::cliente::kClaveDeEnlaces) == L"Software\\Classes\\ventrik");
}

namespace {

std::wstring leer_valor(const std::wstring& clave, const wchar_t* nombre, DWORD* tipo_leido = nullptr) {
  HKEY abierta = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, clave.c_str(), 0, KEY_QUERY_VALUE, &abierta) != ERROR_SUCCESS) {
    return L"(falta)";
  }
  std::vector<wchar_t> valor(4096);
  DWORD tipo = 0;
  DWORD bytes = static_cast<DWORD>((valor.size() - 1) * sizeof(wchar_t));
  const bool hay =
      RegQueryValueExW(abierta, nombre, nullptr, &tipo, reinterpret_cast<BYTE*>(valor.data()), &bytes) == ERROR_SUCCESS;
  RegCloseKey(abierta);
  if (tipo_leido != nullptr) {
    *tipo_leido = tipo;
  }
  return hay ? std::wstring(valor.data()) : L"(falta)";
}

void poner_valor(const std::wstring& clave, const std::wstring& valor) {
  HKEY abierta = nullptr;
  REQUIRE(RegOpenKeyExW(HKEY_CURRENT_USER, clave.c_str(), 0, KEY_SET_VALUE, &abierta) == ERROR_SUCCESS);
  CHECK(RegSetValueExW(abierta, nullptr, 0, REG_SZ, reinterpret_cast<const BYTE*>(valor.c_str()),
                       static_cast<DWORD>((valor.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS);
  RegCloseKey(abierta);
}

FILETIME escrita(const std::wstring& clave) {
  FILETIME cuando{};
  HKEY abierta = nullptr;
  REQUIRE(RegOpenKeyExW(HKEY_CURRENT_USER, clave.c_str(), 0, KEY_QUERY_VALUE, &abierta) == ERROR_SUCCESS);
  RegQueryInfoKeyW(abierta, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                   &cuando);
  RegCloseKey(abierta);
  return cuando;
}

bool misma_fecha(const FILETIME& a, const FILETIME& b) {
  return a.dwLowDateTime == b.dwLowDateTime && a.dwHighDateTime == b.dwHighDateTime;
}

}

TEST_CASE("Los enlaces ventrik:// se anotan en una clave de prueba solo si faltan o apuntan a otro lado") {
  const std::wstring base = L"Software\\VentrikPruebaDeEnlaces" + std::to_wstring(GetCurrentProcessId());
  const std::wstring clave = base + L"\\ventrik";
  const std::wstring comando = clave + L"\\shell\\open\\command";
  std::vector<wchar_t> ruta(32768);
  const DWORD largo = GetModuleFileNameW(nullptr, ruta.data(), static_cast<DWORD>(ruta.size()));
  const std::wstring esperado = L"\"" + std::wstring(ruta.data(), largo) + L"\" --enlace \"%1\"";
  CHECK(leer_valor(comando, nullptr) == L"(falta)");
  REQUIRE(ventrik::cliente::anotar_enlaces(clave));
  DWORD tipo = 0;
  CHECK(leer_valor(comando, nullptr, &tipo) == esperado);
  CHECK(tipo == REG_SZ);
  CHECK(leer_valor(clave, L"URL Protocol", &tipo).empty());
  CHECK(tipo == REG_SZ);
  CHECK(leer_valor(clave, nullptr) == L"URL:Ventrik");
  const FILETIME antes = escrita(comando);
  Sleep(30);
  CHECK(ventrik::cliente::anotar_enlaces(clave));
  CHECK(misma_fecha(escrita(comando), antes));
  poner_valor(comando, L"\"C:\\otro\\ventrik.exe\" --enlace \"%1\"");
  CHECK(ventrik::cliente::anotar_enlaces(clave));
  CHECK(leer_valor(comando, nullptr) == esperado);
  for (const std::wstring& borrar : {comando, clave + L"\\shell\\open", clave + L"\\shell", clave, base}) {
    CHECK(RegDeleteKeyW(HKEY_CURRENT_USER, borrar.c_str()) == ERROR_SUCCESS);
  }
  CHECK(leer_valor(clave, nullptr) == L"(falta)");
}
