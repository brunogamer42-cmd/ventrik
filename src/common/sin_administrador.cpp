#include "common/sin_administrador.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <windows.h>
#include <shellapi.h>
#include <winsafer.h>

#include "common/proceso.h"

namespace ventrik {

namespace {

HANDLE hijo = nullptr;

using ManijaHandle = std::unique_ptr<void, decltype(&CloseHandle)>;

BOOL WINAPI al_cortar(DWORD) {
  if (hijo != nullptr) {
    WaitForSingleObject(hijo, INFINITE);
  }
  return TRUE;
}

}

bool es_administrador() {
  SID_IDENTIFIER_AUTHORITY autoridad_nt = SECURITY_NT_AUTHORITY;
  PSID sid = nullptr;
  if (AllocateAndInitializeSid(&autoridad_nt, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0,
                               &sid) == FALSE) {
    return true;
  }
  BOOL miembro = FALSE;
  const BOOL resultado = CheckTokenMembership(nullptr, sid, &miembro);
  FreeSid(sid);
  if (resultado == FALSE) {
    return true;
  }
  return miembro != FALSE;
}

std::wstring linea_sin_administrador(std::wstring_view linea_de_comandos) {
  if (linea_de_comandos.empty()) {
    return std::wstring();
  }
  if (linea_de_comandos[0] == L' ' || linea_de_comandos[0] == L'\t') {
    return std::wstring();
  }

  bool en_comillas = false;
  std::size_t fin = linea_de_comandos.size();
  for (std::size_t i = 0; i < linea_de_comandos.size(); ++i) {
    const wchar_t caracter = linea_de_comandos[i];
    if (caracter == L'"') {
      en_comillas = !en_comillas;
    } else if (!en_comillas && (caracter == L' ' || caracter == L'\t')) {
      fin = i;
      break;
    }
  }
  if (en_comillas) {
    return std::wstring();
  }

  const std::wstring_view opcion(kOpcionSinAdministrador);
  const std::wstring_view nombre = linea_de_comandos.substr(0, fin);
  const std::wstring_view resto = linea_de_comandos.substr(fin);
  const std::size_t total = nombre.size() + static_cast<std::size_t>(1) + opcion.size() + resto.size();
  if (total >= static_cast<std::size_t>(32767)) {
    return std::wstring();
  }

  std::wstring resultado;
  resultado.reserve(total);
  resultado.append(nombre.data(), nombre.size());
  resultado.push_back(L' ');
  resultado.append(opcion.data(), opcion.size());
  if (!resto.empty()) {
    resultado.append(resto.data(), resto.size());
  }
  return resultado;
}

Reapertura volver_a_abrir_sin_administrador(const wchar_t* linea_de_comandos, unsigned long& salida) {
  if (linea_de_comandos == nullptr) {
    return Reapertura::fallo;
  }
  if (!es_administrador()) {
    return Reapertura::no_hace_falta;
  }

  int numero_argumentos = 0;
  wchar_t** argumentos = CommandLineToArgvW(linea_de_comandos, &numero_argumentos);
  bool trae_opcion = false;
  if (argumentos != nullptr) {
    for (int i = 1; i < numero_argumentos; ++i) {
      if (std::wstring_view(argumentos[i]) == kOpcionSinAdministrador) {
        trae_opcion = true;
        break;
      }
    }
    LocalFree(argumentos);
  }
  if (trae_opcion) {
    return Reapertura::fallo;
  }

  SAFER_LEVEL_HANDLE nivel = nullptr;
  if (SaferCreateLevel(SAFER_SCOPEID_USER, SAFER_LEVELID_NORMALUSER, SAFER_LEVEL_OPEN, &nivel, nullptr) == FALSE) {
    return Reapertura::fallo;
  }
  HANDLE token_raw = nullptr;
  const BOOL calculado = SaferComputeTokenFromLevel(nivel, nullptr, &token_raw, 0, nullptr);
  SaferCloseLevel(nivel);
  if (calculado == FALSE) {
    return Reapertura::fallo;
  }
  ManijaHandle manija_token(token_raw, CloseHandle);

  if (!es_windows_xp()) {
    SID_IDENTIFIER_AUTHORITY autoridad = SECURITY_MANDATORY_LABEL_AUTHORITY;
    PSID sid = nullptr;
    if (AllocateAndInitializeSid(&autoridad, 1, SECURITY_MANDATORY_MEDIUM_RID, 0, 0, 0, 0, 0, 0, 0, &sid) == FALSE) {
      return Reapertura::fallo;
    }
    TOKEN_MANDATORY_LABEL etiqueta = {};
    etiqueta.Label.Attributes = SE_GROUP_INTEGRITY;
    etiqueta.Label.Sid = sid;
    const DWORD largo = static_cast<DWORD>(sizeof(TOKEN_MANDATORY_LABEL) + GetLengthSid(sid));
    if (SetTokenInformation(token_raw, TokenIntegrityLevel, &etiqueta, largo) == FALSE) {
      FreeSid(sid);
      return Reapertura::fallo;
    }
    FreeSid(sid);
  }

  std::vector<wchar_t> exe(32768);
  const DWORD largo_exe = GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size()));
  if (largo_exe == 0 || largo_exe >= static_cast<DWORD>(exe.size())) {
    return Reapertura::fallo;
  }

  std::wstring linea_del_hijo = linea_sin_administrador(linea_de_comandos);
  if (linea_del_hijo.empty()) {
    return Reapertura::fallo;
  }

  STARTUPINFOW inicio = {};
  inicio.cb = sizeof(inicio);
  inicio.dwFlags = STARTF_USESTDHANDLES;
  HANDLE entrada = GetStdHandle(STD_INPUT_HANDLE);
  HANDLE salida_std = GetStdHandle(STD_OUTPUT_HANDLE);
  HANDLE error = GetStdHandle(STD_ERROR_HANDLE);
  if (entrada != nullptr && entrada != INVALID_HANDLE_VALUE) {
    SetHandleInformation(entrada, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
    inicio.hStdInput = entrada;
  }
  if (salida_std != nullptr && salida_std != INVALID_HANDLE_VALUE) {
    SetHandleInformation(salida_std, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
    inicio.hStdOutput = salida_std;
  }
  if (error != nullptr && error != INVALID_HANDLE_VALUE) {
    SetHandleInformation(error, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
    inicio.hStdError = error;
  }

  HANDLE job_raw = CreateJobObjectW(nullptr, nullptr);
  if (job_raw == nullptr) {
    return Reapertura::fallo;
  }
  ManijaHandle manija_job(job_raw, CloseHandle);
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limite = {};
  limite.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_BREAKAWAY_OK;
  if (SetInformationJobObject(job_raw, JobObjectExtendedLimitInformation, &limite, sizeof(limite)) == FALSE) {
    return Reapertura::fallo;
  }

  PROCESS_INFORMATION info = {};
  if (CreateProcessAsUserW(token_raw, exe.data(), &linea_del_hijo[0], nullptr, nullptr, TRUE, CREATE_SUSPENDED,
                           nullptr, nullptr, &inicio, &info) == FALSE) {
    return Reapertura::fallo;
  }
  ManijaHandle manija_proc(info.hProcess, CloseHandle);
  ManijaHandle manija_thread(info.hThread, CloseHandle);

  AssignProcessToJobObject(job_raw, info.hProcess);

  hijo = info.hProcess;
  SetConsoleCtrlHandler(al_cortar, TRUE);

  const DWORD reanudar = ResumeThread(info.hThread);
  if (reanudar == static_cast<DWORD>(-1)) {
    TerminateProcess(info.hProcess, 1);
    SetConsoleCtrlHandler(al_cortar, FALSE);
    hijo = nullptr;
    return Reapertura::fallo;
  }
  manija_thread.reset();

  const bool termino = WaitForSingleObject(info.hProcess, INFINITE) == WAIT_OBJECT_0;
  DWORD codigo = 0;
  const bool leido = termino && GetExitCodeProcess(info.hProcess, &codigo) != FALSE;
  SetConsoleCtrlHandler(al_cortar, FALSE);
  hijo = nullptr;
  if (!leido) {
    return Reapertura::fallo;
  }
  salida = codigo;
  return Reapertura::reabierto;
}

}

