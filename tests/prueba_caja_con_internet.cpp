#include <string>
#include <vector>

#include <windows.h>

#include "antivirus_falso.h"
#include "common/antivirus/caja.h"

#include <doctest/doctest.h>

namespace ventrik::antivirus {
namespace {

using namespace falso;

bool hay_contenedores() {
  const HMODULE userenv = LoadLibraryW(L"userenv.dll");
  return userenv != nullptr && GetProcAddress(userenv, "CreateAppContainerProfile") != nullptr;
}

bool copiar_carpeta(const std::wstring& origen, const std::wstring& destino) {
  WIN32_FIND_DATAW dato{};
  const HANDLE h = FindFirstFileW((origen + L"\\*").c_str(), &dato);
  if (h == INVALID_HANDLE_VALUE) {
    return false;
  }
  bool bien = true;
  do {
    if ((dato.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
      bien = copiar(origen + L"\\" + dato.cFileName, destino + L"\\" + dato.cFileName) && bien;
    }
  } while (FindNextFileW(h, &dato) != 0);
  FindClose(h);
  return bien;
}

TEST_CASE("despues de una caja con internet, una caja comun sigue arrancando programas de esa carpeta con sus DLL" *
          doctest::timeout(120)) {
  const std::wstring origen = carpeta_clamav_real();
  if (!existe(origen + L"\\clamscan.exe") || !existe(origen + L"\\freshclam.exe") || !hay_contenedores()) {
    MESSAGE("Sin ClamAV real o sin AppContainer (antes de Windows 8): se saltea");
    return;
  }
  CarpetaTemporal programa(L"paquetes_prog");
  CarpetaTemporal datos(L"paquetes_datos");
  CarpetaTemporal otra(L"paquetes_otra");
  REQUIRE(copiar_carpeta(origen, programa.ruta));
  const auto correr = [&](bool con_internet, const std::wstring& exe, const std::wstring& escribible) {
    PedidoDeCaja p;
    p.programa = programa.ruta + L"\\" + exe;
    p.argumentos = {L"--version"};
    p.carpeta_de_trabajo = programa.ruta;
    p.carpeta_escribible = escribible;
    p.con_internet = con_internet;
    p.techo_de_memoria = 1024ull * 1024 * 1024;
    return correr_en_caja(p);
  };
  const ResultadoDeCaja antes = correr(false, L"clamscan.exe", otra.ruta);
  CAPTURE(antes.salida);
  CAPTURE(antes.codigo);
  REQUIRE(antes.fin == FinDeCaja::termino);
  REQUIRE(antes.codigo == 0u);
  REQUIRE(antes.salida.find("ClamAV") != std::string::npos);
  const ResultadoDeCaja con_internet = correr(true, L"freshclam.exe", datos.ruta);
  CAPTURE(con_internet.salida);
  CAPTURE(con_internet.errores);
  CAPTURE(con_internet.codigo);
  CHECK(con_internet.fin == FinDeCaja::termino);
  CHECK((con_internet.salida + con_internet.errores).find("freshclam.conf") != std::string::npos);
  const ResultadoDeCaja despues = correr(false, L"clamscan.exe", otra.ruta);
  CAPTURE(despues.salida);
  CAPTURE(despues.codigo);
  CHECK(despues.fin == FinDeCaja::termino);
  CHECK(despues.codigo == 0u);
  CHECK(despues.salida.find("ClamAV") != std::string::npos);
}

}
}
