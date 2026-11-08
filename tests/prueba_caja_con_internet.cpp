#include <string>
#include <vector>

#include <windows.h>
#include <aclapi.h>
#include <sddl.h>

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

bool dar_a_un_paquete_ajeno(const std::wstring& carpeta) {
  PSID ajeno = nullptr;
  if (ConvertStringSidToSidW(L"S-1-15-2-1-2-3-4-5-6-7", &ajeno) == 0) {
    return false;
  }
  PACL actual = nullptr;
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  EXPLICIT_ACCESSW entrada{};
  entrada.grfAccessPermissions = GENERIC_ALL;
  entrada.grfAccessMode = GRANT_ACCESS;
  entrada.grfInheritance = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
  entrada.Trustee.TrusteeForm = TRUSTEE_IS_SID;
  entrada.Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
  entrada.Trustee.ptstrName = reinterpret_cast<LPWSTR>(ajeno);
  PACL nueva = nullptr;
  const bool bien = GetNamedSecurityInfoW(carpeta.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr,
                                          &actual, nullptr, &descriptor) == ERROR_SUCCESS &&
                    SetEntriesInAclW(1, &entrada, actual, &nueva) == ERROR_SUCCESS &&
                    SetNamedSecurityInfoW(const_cast<wchar_t*>(carpeta.c_str()), SE_FILE_OBJECT,
                                          DACL_SECURITY_INFORMATION, nullptr, nullptr, nueva, nullptr) == ERROR_SUCCESS;
  LocalFree(nueva);
  LocalFree(descriptor);
  LocalFree(ajeno);
  return bien;
}

TEST_CASE("ClamAV real lee su base aunque la carpeta herede permiso para un paquete ajeno" * doctest::timeout(120)) {
  if (!hay_clamav_real() || !hay_contenedores() || !hay_memoria_para_analizar()) {
    MESSAGE("Sin ClamAV real, sin paquetes (antes de Windows 8) o sin 1,5 GB libres: se saltea");
    return;
  }
  CarpetaTemporal base(L"base_ajena");
  CarpetaTemporal trabajo(L"base_ajena_trabajo");
  REQUIRE(dar_a_un_paquete_ajeno(base.ruta));
  for (const wchar_t* nombre : {L"main.cvd", L"daily.cvd", L"bytecode.cvd"}) {
    REQUIRE(copiar(base_oficial() + L"\\" + nombre, base.ruta + L"\\" + nombre));
  }
  const std::wstring archivo = trabajo.ruta + L"\\comun.txt";
  escribir_bytes(archivo, "un documento de texto cualquiera para la prueba");
  Opciones o;
  o.clamav = Programas{carpeta_clamav_real(), huellas_de_clamav()};
  o.carpeta_base = base.ruta;
  o.carpeta_trabajo = trabajo.ruta;
  o.techo_de_memoria = 3ull * 1024 * 1024 * 1024;
  const auto clam = clamav(o, entorno_de_la_pc(nullptr));
  std::vector<Resultado> r;
  CHECK(clam->analizar({ArchivoAAnalizar{archivo, 47}}, r) == Problema::ninguno);
  REQUIRE(r.size() == 1);
  CHECK(r[0].conclusion == Conclusion::limpio);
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

TEST_CASE("permitir_lectura_a_los_paquetes deja leer una carpeta con un paquete ajeno y no hace nada sin carpeta") {
  CHECK_FALSE(permitir_lectura_a_los_paquetes(L"C:\\no\\existe\\esta\\carpeta"));
  if (!hay_contenedores()) {
    CHECK_FALSE(permitir_lectura_a_los_paquetes(carpeta_del_exe()));
    return;
  }
  CarpetaTemporal carpeta(L"paquete_ajeno");
  REQUIRE(dar_a_un_paquete_ajeno(carpeta.ruta));
  CHECK(permitir_lectura_a_los_paquetes(carpeta.ruta));
  CHECK(permitir_lectura_a_los_paquetes(carpeta.ruta));
  PACL dacl = nullptr;
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  REQUIRE(GetNamedSecurityInfoW(carpeta.ruta.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr,
                                &dacl, nullptr, &descriptor) == ERROR_SUCCESS);
  LPWSTR texto = nullptr;
  REQUIRE(ConvertSecurityDescriptorToStringSecurityDescriptorW(descriptor, SDDL_REVISION_1, DACL_SECURITY_INFORMATION,
                                                               &texto, nullptr) != 0);
  const std::wstring sddl = texto;
  LocalFree(texto);
  LocalFree(descriptor);
  CHECK(sddl.find(L";;;AC)") != std::wstring::npos);
  CHECK(sddl.find(L";;;AC)") == sddl.rfind(L";;;AC)"));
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
