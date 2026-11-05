#include <winsock2.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include <windows.h>
#include <sddl.h>

#include "antivirus_falso.h"
#include "common/antivirus/caja.h"
#include "common/red/red.h"
#include "common/utf.h"

#include <doctest/doctest.h>

namespace ventrik::antivirus {
using namespace falso;

namespace {

constexpr DWORD kEsperaMs = 10000;

using Sid = std::vector<BYTE>;

struct Sistema {
  DWORD mayor = 5;
  DWORD menor = 1;
  std::string texto = "desconocida";
};

Sistema leer_sistema() {
  Sistema so;
  OSVERSIONINFOEXW info{};
  info.dwOSVersionInfoSize = sizeof(info);
  using LeerVersion = LONG(WINAPI*)(OSVERSIONINFOW*);
  const auto leer = reinterpret_cast<LeerVersion>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
  if (leer != nullptr && leer(reinterpret_cast<OSVERSIONINFOW*>(&info)) == 0) {
    so.mayor = info.dwMajorVersion;
    so.menor = info.dwMinorVersion;
    so.texto = std::to_string(info.dwMajorVersion) + "." + std::to_string(info.dwMinorVersion) + " build " +
               std::to_string(info.dwBuildNumber) + " SP " + std::to_string(info.wServicePackMajor) + " (" +
               a_utf8(info.szCSDVersion) + ")";
  }
  return so;
}

std::string hex(DWORD valor) {
  std::string texto = "0x";
  for (int corrimiento = 28; corrimiento >= 0; corrimiento -= 4) {
    texto.push_back("0123456789ABCDEF"[(valor >> corrimiento) & 0xFu]);
  }
  return texto;
}

std::string una_linea(const std::string& texto, std::size_t maximo = 600) {
  std::string linea;
  const std::size_t desde = std::min(texto.find_first_not_of("\r\n "), texto.size());
  for (const char c : texto.substr(desde, maximo)) {
    if (c == '\n') {
      linea += " / ";
    } else if (c != '\r') {
      linea.push_back(c);
    }
  }
  return linea;
}

const char* nombre_del_fin(FinDeCaja fin) {
  switch (fin) {
    case FinDeCaja::termino:
      return "termino";
    case FinDeCaja::tiempo:
      return "tiempo";
    case FinDeCaja::memoria:
      return "memoria";
    case FinDeCaja::se_cayo:
      return "se_cayo";
    case FinDeCaja::sin_caja:
      return "sin_caja";
    case FinDeCaja::no_arranco:
      return "no_arranco";
    case FinDeCaja::salida_demasiado_larga:
      return "salida_demasiado_larga";
    case FinDeCaja::cancelado:
      return "cancelado";
  }
  return "?";
}

Sid sid_conocido(WELL_KNOWN_SID_TYPE tipo) {
  Sid sid(SECURITY_MAX_SID_SIZE);
  DWORD tam = SECURITY_MAX_SID_SIZE;
  if (CreateWellKnownSid(tipo, nullptr, sid.data(), &tam) == 0) {
    sid.clear();
  }
  return sid;
}

Sid sid_de_la_sesion(HANDLE token) {
  DWORD largo = 0;
  GetTokenInformation(token, TokenGroups, nullptr, 0, &largo);
  std::vector<BYTE> datos(largo);
  if (largo < sizeof(TOKEN_GROUPS) || GetTokenInformation(token, TokenGroups, datos.data(), largo, &largo) == 0) {
    return Sid();
  }
  const auto* grupos = reinterpret_cast<const TOKEN_GROUPS*>(datos.data());
  for (DWORD i = 0; i < grupos->GroupCount; ++i) {
    if ((grupos->Groups[i].Attributes & SE_GROUP_LOGON_ID) == SE_GROUP_LOGON_ID) {
      const auto* sid = static_cast<const BYTE*>(grupos->Groups[i].Sid);
      return Sid(sid, sid + GetLengthSid(grupos->Groups[i].Sid));
    }
  }
  return Sid();
}

std::string texto_del_sid(PSID sid) {
  LPWSTR texto = nullptr;
  if (sid == nullptr || ConvertSidToStringSidW(sid, &texto) == 0) {
    return "?";
  }
  const std::string resultado = a_utf8(texto);
  LocalFree(texto);
  return resultado;
}

Manija token_propio() {
  HANDLE propio = nullptr;
  OpenProcessToken(GetCurrentProcess(), TOKEN_DUPLICATE | TOKEN_ASSIGN_PRIMARY | TOKEN_QUERY | TOKEN_ADJUST_DEFAULT,
                   &propio);
  return Manija(propio);
}

Manija restringido(HANDLE propio, DWORD bandera, std::vector<Sid> restrictivos, bool como_la_caja, bool baja,
                   DWORD& error) {
  Sid admins = sid_conocido(WinBuiltinAdministratorsSid);
  Sid avanzados = sid_conocido(WinBuiltinPowerUsersSid);
  SID_AND_ATTRIBUTES desactivar[2] = {{admins.data(), 0}, {avanzados.data(), 0}};
  std::vector<SID_AND_ATTRIBUTES> lista;
  for (Sid& sid : restrictivos) {
    lista.push_back(SID_AND_ATTRIBUTES{sid.data(), 0});
  }
  HANDLE nuevo = nullptr;
  if (CreateRestrictedToken(propio, (como_la_caja ? DISABLE_MAX_PRIVILEGE : 0) | bandera, como_la_caja ? 2 : 0,
                            como_la_caja ? desactivar : nullptr, 0, nullptr, static_cast<DWORD>(lista.size()),
                            lista.empty() ? nullptr : lista.data(), &nuevo) == 0) {
    error = GetLastError();
    return Manija();
  }
  Manija token(nuevo);
  if (baja) {
    Sid etiqueta_baja = sid_conocido(WinLowLabelSid);
    TOKEN_MANDATORY_LABEL etiqueta{};
    etiqueta.Label.Sid = etiqueta_baja.data();
    etiqueta.Label.Attributes = SE_GROUP_INTEGRITY;
    if (etiqueta_baja.empty() ||
        SetTokenInformation(token.get(), TokenIntegrityLevel, &etiqueta,
                            static_cast<DWORD>(sizeof(etiqueta) + GetLengthSid(etiqueta_baja.data()))) == 0) {
      error = GetLastError();
      return Manija();
    }
  }
  return token;
}

std::string medir_restriccion(HANDLE token) {
  std::string texto = "IsTokenRestricted " + std::to_string(IsTokenRestricted(token));
  HANDLE copia = nullptr;
  if (DuplicateToken(token, SecurityIdentification, &copia) == 0) {
    return texto + ", DuplicateToken error " + std::to_string(GetLastError());
  }
  const Manija imitacion(copia);
  DWORD largo = 0;
  SetLastError(0);
  const BOOL sin_lugar = GetTokenInformation(token, TokenUser, nullptr, 0, &largo);
  texto += ", TokenUser " + std::to_string(sin_lugar) + " largo " + std::to_string(largo) + " error " +
           std::to_string(GetLastError());
  if (largo < sizeof(TOKEN_USER) || largo > 4096u) {
    return texto;
  }
  std::vector<BYTE> datos(largo);
  if (GetTokenInformation(token, TokenUser, datos.data(), largo, &largo) == 0) {
    return texto + ", TokenUser error " + std::to_string(GetLastError());
  }
  const PSID usuario = reinterpret_cast<const TOKEN_USER*>(datos.data())->User.Sid;
  texto += ", usuario " + texto_del_sid(usuario);
  std::vector<BYTE> lista(sizeof(ACL) + sizeof(ACCESS_ALLOWED_ACE) + GetLengthSid(usuario));
  SECURITY_DESCRIPTOR descriptor{};
  const bool armado =
      InitializeAcl(reinterpret_cast<PACL>(lista.data()), static_cast<DWORD>(lista.size()), ACL_REVISION) != 0 &&
      AddAccessAllowedAce(reinterpret_cast<PACL>(lista.data()), ACL_REVISION, FILE_ALL_ACCESS, usuario) != 0 &&
      InitializeSecurityDescriptor(&descriptor, SECURITY_DESCRIPTOR_REVISION) != 0 &&
      SetSecurityDescriptorDacl(&descriptor, TRUE, reinterpret_cast<PACL>(lista.data()), FALSE) != 0 &&
      SetSecurityDescriptorOwner(&descriptor, usuario, FALSE) != 0 &&
      SetSecurityDescriptorGroup(&descriptor, usuario, FALSE) != 0;
  if (!armado) {
    return texto + ", descriptor error " + std::to_string(GetLastError());
  }
  GENERIC_MAPPING mapa = {FILE_GENERIC_READ, FILE_GENERIC_WRITE, FILE_GENERIC_EXECUTE, FILE_ALL_ACCESS};
  for (const DWORD pedido : {static_cast<DWORD>(FILE_READ_DATA), static_cast<DWORD>(FILE_WRITE_DATA)}) {
    PRIVILEGE_SET privilegios{};
    DWORD largo_privilegios = sizeof(privilegios);
    DWORD dado = 0;
    BOOL estado = FALSE;
    SetLastError(0);
    const BOOL hecho = AccessCheck(&descriptor, imitacion.get(), pedido, &mapa, &privilegios, &largo_privilegios,
                                   &dado, &estado);
    texto += std::string(pedido == FILE_READ_DATA ? ", leer" : ", escribir") + ": AccessCheck " +
             std::to_string(hecho) + " error " + std::to_string(GetLastError()) + " estado " + std::to_string(estado) +
             " dado " + hex(dado);
  }
  return texto + ", restringe_solo_la_escritura " + (restringe_solo_la_escritura(token) ? "si" : "no");
}

enum class Escritorio { propio, del_usuario, estacion_propia };

const char* nombre_del_escritorio(Escritorio tipo) {
  return tipo == Escritorio::propio ? "escritorio propio" : tipo == Escritorio::del_usuario ? "WinSta0\\Default"
                                                                                            : "estacion propia";
}

class Lugar {
 public:
  Lugar(Escritorio tipo, const Sistema& so);
  ~Lugar() {
    if (escritorio_ != nullptr) {
      CloseDesktop(escritorio_);
    }
    if (estacion_ != nullptr) {
      CloseWindowStation(estacion_);
    }
  }
  Lugar(const Lugar&) = delete;
  Lugar& operator=(const Lugar&) = delete;

  std::wstring nombre;
  std::string error;

 private:
  HDESK escritorio_ = nullptr;
  HWINSTA estacion_ = nullptr;
};

Lugar::Lugar(Escritorio tipo, const Sistema& so) {
  if (tipo == Escritorio::del_usuario) {
    nombre = L"WinSta0\\Default";
    return;
  }
  const std::wstring etiqueta = so.mayor >= 6 ? L"S:(ML;;NW;;;LW)" : L"";
  const bool ocho = so.mayor > 6 || (so.mayor == 6 && so.menor >= 2);
  const HWINSTA original = GetProcessWindowStation();
  std::array<wchar_t, 256> actual{};
  DWORD necesarios = 0;
  GetUserObjectInformationW(original, UOI_NAME, actual.data(), static_cast<DWORD>(sizeof(actual)), &necesarios);
  actual.back() = L'\0';
  std::wstring estacion = actual.data();
  SECURITY_ATTRIBUTES atributos{};
  atributos.nLength = sizeof(atributos);
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  if (tipo == Escritorio::estacion_propia) {
    if (ConvertStringSecurityDescriptorToSecurityDescriptorW((L"D:(A;;GA;;;WD)(A;;GA;;;SY)" + etiqueta).c_str(),
                                                             SDDL_REVISION_1, &descriptor, nullptr) == 0) {
      error = "descriptor de la estacion error " + std::to_string(GetLastError());
      return;
    }
    atributos.lpSecurityDescriptor = descriptor;
    estacion_ = CreateWindowStationW(nullptr, 0, WINSTA_ALL_ACCESS, &atributos);
    const DWORD fallo = GetLastError();
    LocalFree(descriptor);
    if (estacion_ == nullptr) {
      error = "CreateWindowStationW error " + std::to_string(fallo);
      return;
    }
    if (GetUserObjectInformationW(estacion_, UOI_NAME, actual.data(), static_cast<DWORD>(sizeof(actual)),
                                  &necesarios) == 0) {
      error = "nombre de la estacion error " + std::to_string(GetLastError());
      return;
    }
    actual.back() = L'\0';
    estacion = actual.data();
    if (SetProcessWindowStation(estacion_) == 0) {
      error = "SetProcessWindowStation error " + std::to_string(GetLastError());
      return;
    }
  }
  const std::wstring propio = nombre_al_azar(L"VentrikCaja");
  const std::wstring sddl =
      std::wstring(L"D:(A;;0x200c7;;;WD)(A;;GA;;;SY)") + (ocho ? L"(A;;0x200c7;;;AC)" : L"") + etiqueta;
  descriptor = nullptr;
  DWORD fallo = 0;
  if (ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1, &descriptor, nullptr) != 0) {
    atributos.lpSecurityDescriptor = descriptor;
    escritorio_ = CreateDesktopW(propio.c_str(), nullptr, nullptr, 0, DESKTOP_CREATEWINDOW, &atributos);
    fallo = GetLastError();
    LocalFree(descriptor);
  } else {
    fallo = GetLastError();
  }
  if (estacion_ != nullptr) {
    SetProcessWindowStation(original);
  }
  if (escritorio_ == nullptr) {
    error = "CreateDesktopW error " + std::to_string(fallo);
    return;
  }
  nombre = estacion + L"\\" + propio;
}

struct Forma {
  bool trabajo = true;
  bool limites_de_interfaz = true;
  bool entorno_de_la_caja = true;
  bool canos = true;
  bool sin_consola = true;
};

std::wstring entorno_como_la_caja(const std::wstring& escribible) {
  std::array<wchar_t, MAX_PATH> carpeta{};
  const UINT largo = GetSystemWindowsDirectoryW(carpeta.data(), MAX_PATH);
  const std::wstring windows(carpeta.data(), largo < MAX_PATH ? largo : 0);
  std::wstring bloque = L"SystemRoot=" + windows + L'\0' + L"TEMP=" + escribible + L'\0' + L"TMP=" + escribible +
                        L'\0' + L"windir=" + windows + L'\0';
  bloque.push_back(L'\0');
  return bloque;
}

std::string lanzar(HANDLE token, const std::wstring& programa, const std::wstring& argumentos, const Lugar& lugar,
                   const std::wstring& escribible, const Forma& forma) {
  if (!lugar.error.empty()) {
    return "sin escritorio: " + lugar.error;
  }
  Manija salida;
  Manija salida_hijo;
  Manija entrada_hijo;
  if (forma.canos) {
    HANDLE lectura = nullptr;
    HANDLE escritura = nullptr;
    HANDLE entrada = nullptr;
    HANDLE entrada_nuestra = nullptr;
    const bool canos_listos = CreatePipe(&lectura, &escritura, nullptr, 1u << 20) != 0 &&
                              CreatePipe(&entrada, &entrada_nuestra, nullptr, 4096) != 0;
    const DWORD fallo = GetLastError();
    salida.reset(lectura);
    salida_hijo.reset(escritura);
    entrada_hijo.reset(entrada);
    const Manija cerrar_entrada(entrada_nuestra);
    if (!canos_listos) {
      return "CreatePipe error " + std::to_string(fallo);
    }
  }
  Manija trabajo;
  if (forma.trabajo) {
    trabajo.reset(CreateJobObjectW(nullptr, nullptr));
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limites{};
    limites.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_ACTIVE_PROCESS | JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE |
                                               JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION;
    limites.BasicLimitInformation.ActiveProcessLimit = 1;
    JOBOBJECT_BASIC_UI_RESTRICTIONS interfaz{};
    interfaz.UIRestrictionsClass = JOB_OBJECT_UILIMIT_DESKTOP | JOB_OBJECT_UILIMIT_DISPLAYSETTINGS |
                                   JOB_OBJECT_UILIMIT_EXITWINDOWS | JOB_OBJECT_UILIMIT_GLOBALATOMS |
                                   JOB_OBJECT_UILIMIT_HANDLES | JOB_OBJECT_UILIMIT_READCLIPBOARD |
                                   JOB_OBJECT_UILIMIT_WRITECLIPBOARD | JOB_OBJECT_UILIMIT_SYSTEMPARAMETERS;
    if (!trabajo ||
        SetInformationJobObject(trabajo.get(), JobObjectExtendedLimitInformation, &limites,
                                static_cast<DWORD>(sizeof(limites))) == 0 ||
        (forma.limites_de_interfaz && SetInformationJobObject(trabajo.get(), JobObjectBasicUIRestrictions, &interfaz,
                                                              static_cast<DWORD>(sizeof(interfaz))) == 0)) {
      return "Job error " + std::to_string(GetLastError());
    }
  }
  std::wstring linea = argumento_con_comillas(programa) + (argumentos.empty() ? L"" : L" " + argumentos);
  std::wstring entorno = forma.entorno_de_la_caja ? entorno_como_la_caja(escribible) : std::wstring();
  std::wstring escritorio = lugar.nombre;
  const std::wstring carpeta = programa.substr(0, programa.find_last_of(L'\\'));
  BOOL en_trabajo = FALSE;
  IsProcessInJob(GetCurrentProcess(), nullptr, &en_trabajo);
  PROCESS_INFORMATION info{};
  bool creado = false;
  DWORD error = 0;
  {
    const CandadoDeProcesos candado;
    STARTUPINFOW inicio{};
    inicio.cb = sizeof(inicio);
    inicio.lpDesktop = &escritorio[0];
    if (forma.canos) {
      SetHandleInformation(salida_hijo.get(), HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
      SetHandleInformation(entrada_hijo.get(), HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
      inicio.dwFlags = STARTF_USESTDHANDLES;
      inicio.hStdInput = entrada_hijo.get();
      inicio.hStdOutput = salida_hijo.get();
      inicio.hStdError = salida_hijo.get();
    }
    for (int intento = 0; intento < (en_trabajo != FALSE ? 2 : 1) && !creado; ++intento) {
      const DWORD banderas = CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT | BELOW_NORMAL_PRIORITY_CLASS |
                             (forma.sin_consola ? DETACHED_PROCESS : CREATE_NO_WINDOW) |
                             (intento == 0 && en_trabajo != FALSE ? CREATE_BREAKAWAY_FROM_JOB : 0);
      const UINT modo = SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
      creado = (token != nullptr
                    ? CreateProcessAsUserW(token, programa.c_str(), &linea[0], nullptr, nullptr, forma.canos, banderas,
                                           entorno.empty() ? nullptr : &entorno[0], carpeta.c_str(), &inicio, &info)
                    : CreateProcessW(programa.c_str(), &linea[0], nullptr, nullptr, forma.canos, banderas,
                                     entorno.empty() ? nullptr : &entorno[0], carpeta.c_str(), &inicio, &info)) != 0;
      error = creado ? 0 : GetLastError();
      SetErrorMode(modo);
    }
    if (forma.canos) {
      SetHandleInformation(salida_hijo.get(), HANDLE_FLAG_INHERIT, 0);
      SetHandleInformation(entrada_hijo.get(), HANDLE_FLAG_INHERIT, 0);
    }
  }
  salida_hijo.reset();
  entrada_hijo.reset();
  if (!creado) {
    return "no arranco: CreateProcess error " + std::to_string(error);
  }
  const Manija proceso(info.hProcess);
  const Manija hilo(info.hThread);
  std::string nota;
  if (trabajo && AssignProcessToJobObject(trabajo.get(), proceso.get()) == 0) {
    nota = ", AssignProcessToJobObject error " + std::to_string(GetLastError());
  }
  ResumeThread(hilo.get());
  const bool colgado = WaitForSingleObject(proceso.get(), kEsperaMs) == WAIT_TIMEOUT;
  if (colgado) {
    TerminateProcess(proceso.get(), 1);
    WaitForSingleObject(proceso.get(), 5000);
  }
  DWORD codigo = 0;
  GetExitCodeProcess(proceso.get(), &codigo);
  std::string texto;
  DWORD disponibles = 0;
  if (salida && PeekNamedPipe(salida.get(), nullptr, 0, nullptr, &disponibles, nullptr) != 0 && disponibles > 0) {
    texto.resize(std::min<DWORD>(disponibles, 65536));
    DWORD leidos = 0;
    ReadFile(salida.get(), &texto[0], static_cast<DWORD>(texto.size()), &leidos, nullptr);
    texto.resize(leidos);
  }
  return std::string(colgado ? "COLGADO 10 s, cerrado; " : "arranco; ") + "codigo " + hex(codigo) + ", salida " +
         std::to_string(texto.size()) + " bytes" + (texto.empty() ? "" : ": " + una_linea(texto, 70)) + nota;
}

struct Lanzable {
  std::string nombre;
  std::wstring ruta;
  std::wstring argumentos;
};

struct Juego {
  std::string nombre;
  std::vector<Sid> sids;
};

std::string correr(const std::wstring& programa, std::vector<std::wstring> argumentos) {
  CarpetaTemporal permitida(L"diag_si");
  PedidoDeCaja p;
  p.programa = programa;
  p.argumentos = std::move(argumentos);
  p.carpeta_de_trabajo = programa.substr(0, programa.find_last_of(L'\\'));
  p.carpeta_escribible = permitida.ruta;
  p.tiempo_maximo = std::chrono::milliseconds(kEsperaMs);
  const ResultadoDeCaja r = correr_en_caja(p);
  return std::string("fin ") + nombre_del_fin(r.fin) + ", codigo " + hex(r.codigo) + ", salida [" +
         una_linea(r.salida) + "], errores [" + una_linea(r.errores) + "]";
}

}

TEST_CASE("Diagnostico de la caja en XP") {
  std::array<wchar_t, 8> valor{};
  const DWORD largo_valor =
      GetEnvironmentVariableW(L"VENTRIK_DIAGNOSTICO", valor.data(), static_cast<DWORD>(valor.size()));
  if (largo_valor != 1 || valor[0] != L'1') {
    MESSAGE("Sin VENTRIK_DIAGNOSTICO=1: se saltea");
    return;
  }
  const Sistema so = leer_sistema();
  const bool vista = so.mayor >= 6;
  MESSAGE("windows | " << so.texto);

  DWORD sesion_id = 0;
  ProcessIdToSessionId(GetCurrentProcessId(), &sesion_id);
  std::array<wchar_t, 256> estacion{};
  std::array<wchar_t, 256> escritorio{};
  DWORD necesarios = 0;
  GetUserObjectInformationW(GetProcessWindowStation(), UOI_NAME, estacion.data(), static_cast<DWORD>(sizeof(estacion)),
                            &necesarios);
  GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, escritorio.data(),
                            static_cast<DWORD>(sizeof(escritorio)), &necesarios);
  estacion.back() = L'\0';
  escritorio.back() = L'\0';
  BOOL en_trabajo = FALSE;
  IsProcessInJob(GetCurrentProcess(), nullptr, &en_trabajo);
  MESSAGE("proceso | sesion " << sesion_id << ", estacion " << a_utf8(estacion.data()) << ", escritorio "
                              << a_utf8(escritorio.data()) << ", en un Job " << (en_trabajo != FALSE ? "si" : "no"));

  const Manija propio = token_propio();
  const Sid nulo = sid_conocido(WinNullSid);
  const Sid todos = sid_conocido(WinWorldSid);
  const Sid restricted = sid_conocido(WinRestrictedCodeSid);
  const Sid sesion = sid_de_la_sesion(propio.get());
  MESSAGE("sids | sesion " << (sesion.empty() ? std::string("(no hay)") : texto_del_sid(const_cast<BYTE*>(sesion.data())))
                           << ", RESTRICTED " << texto_del_sid(const_cast<BYTE*>(restricted.data())));
  const DWORD de_la_version = bandera_de_solo_escritura(so.mayor);
  MESSAGE("caja | se_puede_armar_la_caja " << (se_puede_armar_la_caja() ? "si" : "no")
                                           << ", bandera_de_solo_escritura(" << so.mayor << ") = "
                                           << hex(de_la_version));

  const std::wstring falso_exe = carpeta_del_exe() + L"\\clamav_falso.exe";
  const std::wstring siete = carpeta_del_exe() + L"\\7zip\\7z.exe";
  const std::wstring freshclam = carpeta_clamav_real() + L"\\freshclam.exe";
  MESSAGE("archivos | clamav_falso.exe " << (existe(falso_exe) ? "si" : "NO") << ", 7zip\\7z.exe "
                                         << (existe(siete) ? "si" : "no") << ", clamav\\freshclam.exe "
                                         << (existe(freshclam) ? "si" : "no"));

  {
    CarpetaTemporal programa(L"diag_prog");
    const std::wstring copia = programa.ruta + L"\\escritorio.exe";
    if (copiar(falso_exe, copia)) {
      MESSAGE("correr_en_caja | escritorio.exe (como prueba_antivirus.cpp:1007) | " << correr(copia, {}));
    }
  }
  if (existe(falso_exe)) {
    MESSAGE("correr_en_caja | clamav_falso.exe sin argumentos (bien = codigo 2) | " << correr(falso_exe, {}));
  }
  if (existe(siete)) {
    MESSAGE("correr_en_caja | 7z i | " << correr(siete, {L"i"}));
  }
  if (existe(freshclam)) {
    MESSAGE("correr_en_caja | freshclam --help | " << correr(freshclam, {L"--help"}));
  }

  const DWORD otra = de_la_version == 0x4u ? 0x8u : 0x4u;
  struct Medida {
    std::string nombre;
    DWORD bandera;
    std::vector<Sid> sids;
    bool como_la_caja;
  };
  const std::vector<Medida> medidas = {
      {"como la caja, bandera de la version " + hex(de_la_version) + ", nulo+todos", de_la_version, {nulo, todos}, true},
      {"como la caja, la otra bandera " + hex(otra) + ", nulo+todos", otra, {nulo, todos}, true},
      {"como la caja, sin bandera, nulo+todos", 0, {nulo, todos}, true},
      {"como prueba_antivirus.cpp:999, 0x8, solo nulo", 0x8, {nulo}, false},
      {"como prueba_antivirus.cpp:999 con 0x4, solo nulo", 0x4, {nulo}, false},
      {"como prueba_antivirus.cpp:1000, sin bandera, solo nulo", 0, {nulo}, false}};
  for (const Medida& m : medidas) {
    DWORD error = 0;
    const Manija token = restringido(propio.get(), m.bandera, m.sids, m.como_la_caja, false, error);
    MESSAGE("restringe | " << m.nombre << " | "
                           << (token ? medir_restriccion(token.get())
                                     : "CreateRestrictedToken error " + std::to_string(error)));
  }

  CarpetaTemporal escribible(L"diag_escribible");
  std::vector<Lanzable> lanzables;
  if (existe(falso_exe)) {
    lanzables.push_back({"clamav_falso (bien = 0x00000002)", falso_exe, L""});
  }
  if (existe(siete)) {
    lanzables.push_back({"7z i (bien = 0x00000000)", siete, L"i"});
  }
  if (existe(freshclam)) {
    lanzables.push_back({"freshclam --help (bien = 0x00000000)", freshclam, L"--help"});
  }
  std::vector<Juego> juegos = {{"nulo+todos (hoy)", {nulo, todos}}, {"nulo+todos+RESTRICTED", {nulo, todos, restricted}}};
  if (!sesion.empty()) {
    juegos.push_back({"nulo+todos+sesion", {nulo, todos, sesion}});
    juegos.push_back({"nulo+todos+sesion+RESTRICTED", {nulo, todos, sesion, restricted}});
  }
  const DWORD banderas[3] = {0, 0x4, 0x8};
  for (const Lanzable& l : lanzables) {
    for (const Escritorio tipo : {Escritorio::propio, Escritorio::del_usuario, Escritorio::estacion_propia}) {
      const std::string fila = "matriz | " + l.nombre + " | " + nombre_del_escritorio(tipo) + " | ";
      {
        const Lugar lugar(tipo, so);
        MESSAGE(fila << "token propio sin restringir (CreateProcessW) | "
                     << lanzar(nullptr, l.ruta, l.argumentos, lugar, escribible.ruta, Forma{}));
      }
      {
        DWORD error = 0;
        const Manija token = restringido(propio.get(), 0, {}, true, vista, error);
        const Lugar lugar(tipo, so);
        MESSAGE(fila << "sin SIDs restrictivos, solo privilegios y grupos sacados | "
                     << (token ? lanzar(token.get(), l.ruta, l.argumentos, lugar, escribible.ruta, Forma{})
                               : "CreateRestrictedToken error " + std::to_string(error)));
      }
      for (const DWORD bandera : banderas) {
        for (const Juego& juego : juegos) {
          DWORD error = 0;
          const Manija token = restringido(propio.get(), bandera, juego.sids, true, vista, error);
          const Lugar lugar(tipo, so);
          MESSAGE(fila << "bandera " << (bandera == 0 ? std::string("ninguna") : hex(bandera)) << ", " << juego.nombre
                       << " | "
                       << (token ? lanzar(token.get(), l.ruta, l.argumentos, lugar, escribible.ruta, Forma{})
                                 : "CreateRestrictedToken error " + std::to_string(error)));
        }
      }
    }
  }

  if (existe(falso_exe)) {
    struct Variante {
      std::string nombre;
      Forma forma;
      bool baja;
    };
    Forma sin_interfaz;
    sin_interfaz.limites_de_interfaz = false;
    Forma sin_trabajo;
    sin_trabajo.trabajo = false;
    Forma heredado;
    heredado.entorno_de_la_caja = false;
    Forma sin_canos;
    sin_canos.canos = false;
    Forma con_consola;
    con_consola.sin_consola = false;
    const std::vector<Variante> variantes = {{"igual que hoy", Forma{}, vista},
                                             {"Job sin limites de interfaz", sin_interfaz, vista},
                                             {"sin Job", sin_trabajo, vista},
                                             {"entorno heredado", heredado, vista},
                                             {"sin canos ni manijas heredadas", sin_canos, vista},
                                             {"CREATE_NO_WINDOW en vez de DETACHED_PROCESS", con_consola, vista},
                                             {"sin integridad baja", Forma{}, false}};
    for (const Variante& v : variantes) {
      DWORD error = 0;
      const Manija token = restringido(propio.get(), de_la_version, {nulo, todos}, true, v.baja, error);
      const Lugar lugar(Escritorio::propio, so);
      MESSAGE("variante | clamav_falso, bandera " << hex(de_la_version) << ", nulo+todos, escritorio propio | " << v.nombre
                                                  << " | "
                                                  << (token ? lanzar(token.get(), falso_exe, L"", lugar,
                                                                     escribible.ruta, v.forma)
                                                            : "CreateRestrictedToken error " + std::to_string(error)));
    }
  }

  const red::Socket oyente = red::escuchar(red::Direccion{0x7F000001, 0});
  const auto donde = red::direccion_local(oyente);
  MESSAGE("red | oyente en 127.0.0.1: "
          << (oyente.valido() && donde ? "puerto " + std::to_string(donde->puerto)
                                       : "error WSA " + std::to_string(WSAGetLastError())));
  if (oyente.valido() && donde) {
    const red::Socket cliente(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    const SOCKET s = static_cast<SOCKET>(cliente.get());
    sockaddr_in propia{};
    propia.sin_family = AF_INET;
    propia.sin_addr.s_addr = htonl(0x7F000002);
    const int atado = bind(s, reinterpret_cast<const sockaddr*>(&propia), static_cast<int>(sizeof(propia)));
    const int error_atar = atado == 0 ? 0 : WSAGetLastError();
    u_long sin_trabarse = 1;
    ioctlsocket(s, FIONBIO, &sin_trabarse);
    sockaddr_in destino{};
    destino.sin_family = AF_INET;
    destino.sin_addr.s_addr = htonl(0x7F000001);
    destino.sin_port = htons(donde->puerto);
    const int conectado = connect(s, reinterpret_cast<const sockaddr*>(&destino), static_cast<int>(sizeof(destino)));
    const int error_conectar = conectado == 0 ? 0 : WSAGetLastError();
    fd_set escritura;
    fd_set falla;
    FD_ZERO(&escritura);
    FD_ZERO(&falla);
    FD_SET(s, &escritura);
    FD_SET(s, &falla);
    timeval espera = {3, 0};
    const int listos = select(0, nullptr, &escritura, &falla, &espera);
    int error_final = 0;
    int largo_error = sizeof(error_final);
    getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error_final), &largo_error);
    MESSAGE("red | socket atado a 127.0.0.2 conecta a 127.0.0.1 | bind " << atado << " WSA " << error_atar
                                                                         << ", connect " << conectado << " WSA "
                                                                         << error_conectar << ", select " << listos
                                                                         << " (escritura "
                                                                         << FD_ISSET(s, &escritura) << ", falla "
                                                                         << FD_ISSET(s, &falla) << "), SO_ERROR "
                                                                         << error_final);
    const red::Direccion origen{0x7F000002, 0};
    const red::Socket otro =
        red::conectar(red::Direccion{0x7F000001, donde->puerto}, std::chrono::milliseconds(3000), nullptr, &origen);
    MESSAGE("red | red::conectar desde 127.0.0.2 | " << std::string(otro.valido() ? "conecto" : "no conecto"));
  }
}

}
