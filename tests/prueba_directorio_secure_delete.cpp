#include <array>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>

#include <windows.h>

#include "directory/base_directorio.h"
#include <doctest/doctest.h>

using ventrik::directorio::BaseDirectorio;
using ventrik::directorio::NombreConocido;

namespace {
std::wstring archivo_de_prueba() {
  std::array<wchar_t, MAX_PATH> carpeta{};
  REQUIRE(GetTempPathW(static_cast<DWORD>(carpeta.size()), carpeta.data()) > 0);
  return std::wstring(carpeta.data()) + L"ventrik_secure_delete_" + std::to_wstring(GetCurrentProcessId()) + L".db";
}

void borrar_base_de_prueba(const std::wstring& archivo) {
  for (const auto* final : {L"", L"-wal", L"-shm", L"-journal"}) {
    DeleteFileW((archivo + final).c_str());
  }
}

bool contiene(const std::wstring& archivo, const std::string& buscado) {
  std::ifstream entrada(archivo.c_str(), std::ios::binary);
  REQUIRE(entrada.good());
  const std::string contenido((std::istreambuf_iterator<char>(entrada)), std::istreambuf_iterator<char>());
  return contenido.find(buscado) != std::string::npos;
}
}

TEST_CASE("SecureDeleteActivo") {
  const std::wstring archivo = archivo_de_prueba();
  borrar_base_de_prueba(archivo);
  const std::string nombre = "ZzMarcaUnicaDeBorrado";
  const std::string en_minusculas = "zzmarcaunicadeborrado";
  {
    auto base = BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    NombreConocido conocido;
    conocido.nombre = nombre;
    conocido.huella.fill(0x5A);
    REQUIRE(base->anotar_nombres(gsl::span<const NombreConocido>(&conocido, 1), 1000));
    CHECK((contiene(archivo, nombre) || contiene(archivo, en_minusculas)));
    CHECK(base->borrar_nombres_viejos(1000 + ventrik::directorio::kMsNombreConocido + 1) == 1);
    CHECK_FALSE(contiene(archivo, nombre));
    CHECK_FALSE(contiene(archivo, en_minusculas));
  }
  borrar_base_de_prueba(archivo);
}
