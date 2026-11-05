#pragma once

#include <array>
#include <string>

#include <windows.h>
#include <aclapi.h>
#include <sddl.h>

#include "common/antivirus/caja.h"

namespace ventrik::antivirus {

class EscritorioDeLaCaja {
 public:
  EscritorioDeLaCaja(bool con_contenedores, bool con_integridad);
  ~EscritorioDeLaCaja();
  EscritorioDeLaCaja(const EscritorioDeLaCaja&) = delete;
  EscritorioDeLaCaja& operator=(const EscritorioDeLaCaja&) = delete;
  bool listo() const { return escritorio_ != nullptr; }
  wchar_t* nombre() { return nombre_.empty() ? nullptr : &nombre_[0]; }

 private:
  HWINSTA estacion_ = nullptr;
  HDESK escritorio_ = nullptr;
  std::wstring nombre_;
};

inline EscritorioDeLaCaja::EscritorioDeLaCaja(bool con_contenedores, bool con_integridad) {
  const CandadoDeProcesos candado;
  const HWINSTA original = GetProcessWindowStation();
  if (original == nullptr) {
    return;
  }

  const std::wstring sddl_estacion = L"D:(A;;0x2037f;;;WD)(A;;GA;;;SY)" +
      (con_contenedores ? std::wstring(L"(A;;0x2037f;;;AC)") : std::wstring()) +
      (con_integridad ? std::wstring(L"S:(ML;;NW;;;LW)") : std::wstring());

  PSECURITY_DESCRIPTOR descriptor = nullptr;
  if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl_estacion.c_str(), SDDL_REVISION_1, &descriptor,
                                                            nullptr)) {
    return;
  }

  SECURITY_ATTRIBUTES atributos = {};
  atributos.nLength = sizeof(atributos);
  atributos.lpSecurityDescriptor = descriptor;
  atributos.bInheritHandle = FALSE;

  estacion_ = CreateWindowStationW(nullptr, 0, WINSTA_ALL_ACCESS | READ_CONTROL | WRITE_DAC, &atributos);
  LocalFree(descriptor);
  if (estacion_ == nullptr) {
    return;
  }

  PACL dacl = nullptr;
  PSECURITY_DESCRIPTOR descriptor_actual = nullptr;
  if (GetSecurityInfo(estacion_, SE_WINDOW_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &dacl, nullptr,
                      &descriptor_actual) != ERROR_SUCCESS) {
    LocalFree(descriptor_actual);
    return;
  }

  BYTE todos[] = {1, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0};
  BYTE paquetes[] = {1, 2, 0, 0, 0, 0, 0, 15, 2, 0, 0, 0, 1, 0, 0, 0};
  std::array<EXPLICIT_ACCESSW, 2> entradas{};
  entradas[0].grfAccessPermissions = 0x2037F;
  entradas[0].grfAccessMode = GRANT_ACCESS;
  entradas[0].grfInheritance = NO_INHERITANCE;
  entradas[0].Trustee.TrusteeForm = TRUSTEE_IS_SID;
  entradas[0].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
  entradas[0].Trustee.ptstrName = reinterpret_cast<LPWSTR>(todos);
  const DWORD cantidad = con_contenedores ? 2u : 1u;
  if (con_contenedores) {
    entradas[1].grfAccessPermissions = 0x2037F;
    entradas[1].grfAccessMode = GRANT_ACCESS;
    entradas[1].grfInheritance = NO_INHERITANCE;
    entradas[1].Trustee.TrusteeForm = TRUSTEE_IS_SID;
    entradas[1].Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
    entradas[1].Trustee.ptstrName = reinterpret_cast<LPWSTR>(paquetes);
  }

  PACL nueva = nullptr;
  const bool bien = SetEntriesInAclW(cantidad, entradas.data(), dacl, &nueva) == ERROR_SUCCESS &&
                    SetSecurityInfo(estacion_, SE_WINDOW_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, nueva,
                                    nullptr) == ERROR_SUCCESS;
  if (nueva != nullptr) {
    LocalFree(nueva);
  }
  LocalFree(descriptor_actual);
  if (!bien) {
    return;
  }

  std::array<wchar_t, 256> estacion{};
  DWORD necesarios = 0;
  if (GetUserObjectInformationW(estacion_, UOI_NAME, estacion.data(), static_cast<DWORD>(sizeof(estacion)),
                                &necesarios) == 0) {
    return;
  }
  estacion.back() = L'\0';
  (void)necesarios;

  const std::wstring propio = nombre_al_azar(L"VentrikCaja");
  if (propio.empty()) {
    return;
  }

  const std::wstring sddl_escritorio = L"D:(A;;0x200c7;;;WD)(A;;GA;;;SY)" +
      (con_contenedores ? std::wstring(L"(A;;0x200c7;;;AC)") : std::wstring()) +
      (con_integridad ? std::wstring(L"S:(ML;;NW;;;LW)") : std::wstring());

  PSECURITY_DESCRIPTOR descriptor_del_escritorio = nullptr;
  if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl_escritorio.c_str(), SDDL_REVISION_1,
                                                            &descriptor_del_escritorio, nullptr)) {
    return;
  }

  SECURITY_ATTRIBUTES atributos_del_escritorio = {};
  atributos_del_escritorio.nLength = sizeof(atributos_del_escritorio);
  atributos_del_escritorio.lpSecurityDescriptor = descriptor_del_escritorio;
  atributos_del_escritorio.bInheritHandle = FALSE;

  if (SetProcessWindowStation(estacion_) == 0) {
    LocalFree(descriptor_del_escritorio);
    return;
  }
  SetLastError(ERROR_SUCCESS);
  escritorio_ = CreateDesktopW(propio.c_str(), nullptr, nullptr, 0, DESKTOP_CREATEWINDOW, &atributos_del_escritorio);
  const bool ya_estaba = GetLastError() == ERROR_ALREADY_EXISTS;
  const bool vuelta = SetProcessWindowStation(original) != 0;
  LocalFree(descriptor_del_escritorio);

  if (escritorio_ != nullptr && (ya_estaba || !vuelta)) {
    CloseDesktop(escritorio_);
    escritorio_ = nullptr;
  }
  if (escritorio_ != nullptr) {
    nombre_ = std::wstring(estacion.data()) + L"\\" + propio;
  }
}

inline EscritorioDeLaCaja::~EscritorioDeLaCaja() {
  if (escritorio_ != nullptr) {
    CloseDesktop(escritorio_);
    escritorio_ = nullptr;
  }
  if (estacion_ != nullptr) {
    CloseWindowStation(estacion_);
    estacion_ = nullptr;
  }
}

}
