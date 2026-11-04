#include "common/antivirus/caja.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <mutex>
#include <string>
#include <vector>

#include <windows.h>
#include <aclapi.h>
#include <sddl.h>

#include "common/cifrado/inicio.h"
#include "common/sistema.h"

namespace ventrik::antivirus {

void CerrarManija::operator()(void* manija) const {
  if (manija != nullptr && manija != INVALID_HANDLE_VALUE) {
    CloseHandle(manija);
  }
}

namespace {

Manija manija(HANDLE h) { return Manija(h == INVALID_HANDLE_VALUE ? nullptr : h); }

struct VersionDeWindows {
  DWORD mayor = 5;
  DWORD menor = 1;
  DWORD build = 0;
};

VersionDeWindows version_de_windows() {
  static const VersionDeWindows version = []() {
    VersionDeWindows v;
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (ntdll != nullptr) {
      using LeerVersion = LONG(WINAPI*)(OSVERSIONINFOW*);
      const auto leer = reinterpret_cast<LeerVersion>(GetProcAddress(ntdll, "RtlGetVersion"));
      if (leer != nullptr) {
        OSVERSIONINFOW info{};
        info.dwOSVersionInfoSize = sizeof(info);
        if (leer(&info) == 0) {
          v.mayor = info.dwMajorVersion;
          v.menor = info.dwMinorVersion;
          v.build = info.dwBuildNumber;
        }
      }
    }
    return v;
  }();
  return version;
}

bool es_vista_o_mas() { return version_de_windows().mayor >= 6; }

bool es_windows_8_o_mas() {
  const auto v = version_de_windows();
  return v.mayor > 6 || (v.mayor == 6 && v.menor >= 2);
}

bool sid_conocido(WELL_KNOWN_SID_TYPE tipo, std::vector<BYTE>& sid) {
  sid.assign(SECURITY_MAX_SID_SIZE, 0);
  DWORD tam = SECURITY_MAX_SID_SIZE;
  return CreateWellKnownSid(tipo, nullptr, sid.data(), &tam) != 0;
}

Manija token_de_la_caja() {
  HANDLE propio = nullptr;
  if (!OpenProcessToken(GetCurrentProcess(), TOKEN_DUPLICATE | TOKEN_ASSIGN_PRIMARY | TOKEN_QUERY | TOKEN_ADJUST_DEFAULT,
                        &propio)) {
    return Manija();
  }
  const Manija token_propio(propio);
  std::vector<BYTE> admins;
  std::vector<BYTE> avanzados;
  std::vector<BYTE> nulo;
  std::vector<BYTE> todos;
  if (!sid_conocido(WinBuiltinAdministratorsSid, admins) || !sid_conocido(WinBuiltinPowerUsersSid, avanzados) ||
      !sid_conocido(WinNullSid, nulo) || !sid_conocido(WinWorldSid, todos)) {
    return Manija();
  }
  SID_AND_ATTRIBUTES desactivar[2] = {{reinterpret_cast<PSID>(admins.data()), 0},
                                      {reinterpret_cast<PSID>(avanzados.data()), 0}};
  SID_AND_ATTRIBUTES restrictivos[2] = {{reinterpret_cast<PSID>(nulo.data()), 0},
                                        {reinterpret_cast<PSID>(todos.data()), 0}};
  const DWORD primera = bandera_de_solo_escritura(version_de_windows().mayor);
  const DWORD banderas[2] = {primera, primera == static_cast<DWORD>(0x4) ? static_cast<DWORD>(WRITE_RESTRICTED)
                                                                          : static_cast<DWORD>(0x4)};
  Manija token;
  for (const DWORD bandera : banderas) {
    HANDLE nuevo = nullptr;
    if (CreateRestrictedToken(propio, DISABLE_MAX_PRIVILEGE | bandera, 2, desactivar, 0, nullptr, 2, restrictivos,
                              &nuevo) != 0) {
      Manija candidato(nuevo);
      if (restringe_solo_la_escritura(candidato.get())) {
        token = std::move(candidato);
        break;
      }
    }
  }
  if (!token) {
    return Manija();
  }
  if (es_vista_o_mas()) {
    std::vector<BYTE> baja;
    if (!sid_conocido(WinLowLabelSid, baja)) {
      return Manija();
    }
    TOKEN_MANDATORY_LABEL etiqueta{};
    etiqueta.Label.Sid = baja.data();
    etiqueta.Label.Attributes = SE_GROUP_INTEGRITY;
    if (!SetTokenInformation(token.get(), TokenIntegrityLevel, &etiqueta,
                             static_cast<DWORD>(sizeof(etiqueta) + GetLengthSid(baja.data())))) {
      return Manija();
    }
  }
  return token;
}

Manija trabajo_de_la_caja(std::uint64_t techo_de_memoria, HANDLE puerto) {
  if (puerto == nullptr || puerto == INVALID_HANDLE_VALUE) {
    return Manija();
  }
  Manija trabajo(CreateJobObjectW(nullptr, nullptr));
  if (!trabajo) {
    return trabajo;
  }
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limites{};
  limites.BasicLimitInformation.LimitFlags =
      JOB_OBJECT_LIMIT_ACTIVE_PROCESS | JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION;
  limites.BasicLimitInformation.ActiveProcessLimit = 1;
  if (techo_de_memoria > 0) {
    limites.BasicLimitInformation.LimitFlags |= JOB_OBJECT_LIMIT_PROCESS_MEMORY;
    limites.ProcessMemoryLimit =
        static_cast<SIZE_T>(std::min<std::uint64_t>(techo_de_memoria, (std::numeric_limits<SIZE_T>::max)()));
  }
  JOBOBJECT_BASIC_UI_RESTRICTIONS interfaz{};
  interfaz.UIRestrictionsClass = JOB_OBJECT_UILIMIT_DESKTOP | JOB_OBJECT_UILIMIT_DISPLAYSETTINGS |
                                 JOB_OBJECT_UILIMIT_EXITWINDOWS | JOB_OBJECT_UILIMIT_GLOBALATOMS |
                                 JOB_OBJECT_UILIMIT_HANDLES | JOB_OBJECT_UILIMIT_READCLIPBOARD |
                                 JOB_OBJECT_UILIMIT_WRITECLIPBOARD | JOB_OBJECT_UILIMIT_SYSTEMPARAMETERS;
  JOBOBJECT_ASSOCIATE_COMPLETION_PORT asociacion{};
  asociacion.CompletionKey = trabajo.get();
  asociacion.CompletionPort = puerto;
  const bool bien_limites = SetInformationJobObject(trabajo.get(), JobObjectExtendedLimitInformation, &limites,
                                                    static_cast<DWORD>(sizeof(limites))) != 0;
  const bool bien_interfaz = SetInformationJobObject(trabajo.get(), JobObjectBasicUIRestrictions, &interfaz,
                                                     static_cast<DWORD>(sizeof(interfaz))) != 0;
  const bool bien_asociacion = SetInformationJobObject(trabajo.get(), JobObjectAssociateCompletionPortInformation,
                                                       &asociacion, static_cast<DWORD>(sizeof(asociacion))) != 0;
  if (!bien_limites || !bien_interfaz || !bien_asociacion) {
    return Manija();
  }
  return trabajo;
}

constexpr DWORD kPermisoDeEscritura = FILE_GENERIC_READ | FILE_GENERIC_WRITE | FILE_GENERIC_EXECUTE | DELETE;
constexpr DWORD kPermisoDeLectura = FILE_GENERIC_READ | FILE_GENERIC_EXECUTE;

bool ya_tiene_permiso(PACL lista, PSID sid, DWORD necesario) {
  if (lista == nullptr) {
    return false;
  }
  ACL_SIZE_INFORMATION info{};
  if (GetAclInformation(lista, &info, sizeof(info), AclSizeInformation) == FALSE) {
    return false;
  }
  for (DWORD i = 0; i < info.AceCount; ++i) {
    void* entrada = nullptr;
    if (GetAce(lista, i, &entrada) == FALSE) {
      return false;
    }
    const ACE_HEADER* cabecera = static_cast<const ACE_HEADER*>(entrada);
    if (cabecera->AceType != ACCESS_ALLOWED_ACE_TYPE) {
      continue;
    }
    if ((cabecera->AceFlags & INHERIT_ONLY_ACE) != 0) {
      continue;
    }
    if ((cabecera->AceFlags & (OBJECT_INHERIT_ACE | CONTAINER_INHERIT_ACE)) !=
        (OBJECT_INHERIT_ACE | CONTAINER_INHERIT_ACE)) {
      continue;
    }
    const ACCESS_ALLOWED_ACE* permitida = static_cast<const ACCESS_ALLOWED_ACE*>(entrada);
    if ((permitida->Mask & necesario) != necesario) {
      continue;
    }
    if (EqualSid(const_cast<PSID>(static_cast<const void*>(&permitida->SidStart)), sid) == 0) {
      continue;
    }
    return true;
  }
  return false;
}

Manija abrir_carpeta(const std::wstring& carpeta, DWORD acceso) {
  Manija h = manija(CreateFileW(carpeta.c_str(), acceso, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
  BY_HANDLE_FILE_INFORMATION info{};
  if (!h || GetFileInformationByHandle(h.get(), &info) == 0 ||
      (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) != FILE_ATTRIBUTE_DIRECTORY) {
    return Manija();
  }
  return h;
}

bool dar_permiso(HANDLE carpeta, PSID sid, DWORD permiso) {
  PACL actual = nullptr;
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  if (GetSecurityInfo(carpeta, SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &actual, nullptr,
                      &descriptor) != ERROR_SUCCESS) {
    return false;
  }
  bool bien = true;
  if (!ya_tiene_permiso(actual, sid, permiso)) {
    EXPLICIT_ACCESSW entrada{};
    entrada.grfAccessPermissions = permiso;
    entrada.grfAccessMode = GRANT_ACCESS;
    entrada.grfInheritance = SUB_CONTAINERS_AND_OBJECTS_INHERIT;
    entrada.Trustee.TrusteeForm = TRUSTEE_IS_SID;
    entrada.Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
    entrada.Trustee.ptstrName = reinterpret_cast<LPWSTR>(sid);
    PACL nueva = nullptr;
    bien = SetEntriesInAclW(1, &entrada, actual, &nueva) == ERROR_SUCCESS &&
           SetSecurityInfo(carpeta, SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, nueva, nullptr) ==
               ERROR_SUCCESS;
    if (nueva != nullptr) {
      LocalFree(nueva);
    }
  }
  LocalFree(descriptor);
  return bien;
}

bool permitir_escritura(const std::wstring& carpeta, std::vector<BYTE>& contenedor) {
  const DWORD acceso = static_cast<DWORD>(READ_CONTROL | WRITE_DAC | FILE_READ_ATTRIBUTES) |
                       (es_vista_o_mas() ? static_cast<DWORD>(WRITE_OWNER) : 0u);
  const Manija h = abrir_carpeta(carpeta, acceso);
  std::vector<BYTE> nulo;
  if (!h || !sid_conocido(WinNullSid, nulo) || !dar_permiso(h.get(), nulo.data(), kPermisoDeEscritura) ||
      (!contenedor.empty() && !dar_permiso(h.get(), contenedor.data(), kPermisoDeEscritura))) {
    return false;
  }
  if (!es_vista_o_mas()) {
    return true;
  }
  PSECURITY_DESCRIPTOR etiqueta = nullptr;
  if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"S:(ML;OICI;NW;;;LW)", SDDL_REVISION_1, &etiqueta,
                                                            nullptr)) {
    return false;
  }
  const bool bien = SetKernelObjectSecurity(h.get(), LABEL_SECURITY_INFORMATION, etiqueta) != 0;
  LocalFree(etiqueta);
  return bien;
}

void permitir_lectura(const std::wstring& carpeta, std::vector<BYTE>& contenedor) {
  const Manija h = abrir_carpeta(carpeta, static_cast<DWORD>(READ_CONTROL | WRITE_DAC | FILE_READ_ATTRIBUTES));
  if (h) {
    dar_permiso(h.get(), contenedor.data(), kPermisoDeLectura);
  }
}

std::vector<BYTE> sid_del_contenedor() {
  static const std::vector<BYTE> sid = []() {
    std::vector<BYTE> copia;
    const HMODULE userenv = cargar_de_sistema(L"userenv.dll");
    if (userenv == nullptr) {
      return copia;
    }
    using Crear = HRESULT(WINAPI*)(PCWSTR, PCWSTR, PCWSTR, PSID_AND_ATTRIBUTES, DWORD, PSID*);
    using Derivar = HRESULT(WINAPI*)(PCWSTR, PSID*);
    const auto crear = reinterpret_cast<Crear>(GetProcAddress(userenv, "CreateAppContainerProfile"));
    const auto derivar = reinterpret_cast<Derivar>(GetProcAddress(userenv, "DeriveAppContainerSidFromAppContainerName"));
    const wchar_t* nombre = L"Ventrik.Caja";
    PSID propio = nullptr;
    if (crear != nullptr && derivar != nullptr &&
        (crear(nombre, nombre, nombre, nullptr, 0, &propio) >= 0 || derivar(nombre, &propio) >= 0) &&
        propio != nullptr) {
      const BYTE* inicio = static_cast<const BYTE*>(propio);
      copia.assign(inicio, inicio + GetLengthSid(propio));
      FreeSid(propio);
    }
    return copia;
  }();
  return sid;
}
class EscritorioDeLaCaja {
 public:
  EscritorioDeLaCaja();
  ~EscritorioDeLaCaja();
  EscritorioDeLaCaja(const EscritorioDeLaCaja&) = delete;
  EscritorioDeLaCaja& operator=(const EscritorioDeLaCaja&) = delete;
  bool listo() const { return escritorio_ != nullptr; }
  wchar_t* nombre() { return nombre_.empty() ? nullptr : &nombre_[0]; }

 private:
  HDESK escritorio_ = nullptr;
  std::wstring nombre_;
};

EscritorioDeLaCaja::EscritorioDeLaCaja() {
  std::array<wchar_t, 256> estacion{};
  DWORD necesarios = 0;
  if (GetUserObjectInformationW(GetProcessWindowStation(), UOI_NAME, estacion.data(),
                                static_cast<DWORD>(sizeof(estacion)), &necesarios) == 0) {
    return;
  }
  estacion.back() = L'\0';
  const std::wstring propio = nombre_al_azar(L"VentrikCaja");
  const std::wstring sddl = std::wstring(L"D:(A;;0x200c7;;;WD)(A;;GA;;;SY)") +
                            (es_windows_8_o_mas() ? L"(A;;0x200c7;;;AC)" : L"") +
                            (es_vista_o_mas() ? L"S:(ML;;NW;;;LW)" : L"");
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  if (propio.empty() ||
      ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1, &descriptor, nullptr) == 0) {
    return;
  }
  SECURITY_ATTRIBUTES atributos{};
  atributos.nLength = sizeof(atributos);
  atributos.lpSecurityDescriptor = descriptor;
  atributos.bInheritHandle = FALSE;
  SetLastError(ERROR_SUCCESS);
  escritorio_ = CreateDesktopW(propio.c_str(), nullptr, nullptr, 0, DESKTOP_CREATEWINDOW, &atributos);
  const bool ya_estaba = GetLastError() == ERROR_ALREADY_EXISTS;
  LocalFree(descriptor);
  if (escritorio_ != nullptr && ya_estaba) {
    CloseDesktop(escritorio_);
    escritorio_ = nullptr;
  }
  if (escritorio_ != nullptr) {
    nombre_ = std::wstring(estacion.data()) + L"\\" + propio;
  }
}

EscritorioDeLaCaja::~EscritorioDeLaCaja() {
  if (escritorio_ != nullptr) {
    CloseDesktop(escritorio_);
  }
}

std::wstring entorno_de_la_caja(const std::wstring& escribible, bool contenedor) {
  std::wstring bloque;
  std::array<wchar_t, MAX_PATH> local{};
  const DWORD largo_local = contenedor ? GetEnvironmentVariableW(L"LOCALAPPDATA", local.data(), MAX_PATH) : 0;
  if (largo_local > 0 && largo_local < MAX_PATH) {
    bloque.append(L"LOCALAPPDATA=");
    bloque.append(local.data(), largo_local);
    bloque.push_back(L'\0');
  }
  wchar_t buffer[MAX_PATH] = {};
  const UINT largo = GetSystemWindowsDirectoryW(buffer, MAX_PATH);
  const bool hay_windows = largo > 0 && largo < MAX_PATH;
  if (hay_windows) {
    bloque.append(L"SystemRoot=");
    bloque.append(buffer, largo);
    bloque.push_back(L'\0');
  }
  bloque.append(L"TEMP=");
  bloque.append(escribible);
  bloque.push_back(L'\0');
  bloque.append(L"TMP=");
  bloque.append(escribible);
  bloque.push_back(L'\0');
  if (hay_windows) {
    bloque.append(L"windir=");
    bloque.append(buffer, largo);
    bloque.push_back(L'\0');
  }
  bloque.push_back(L'\0');
  return bloque;
}

}

std::mutex& candado_para_crear_procesos() {
  static std::mutex candado;
  return candado;
}

CandadoDeProcesos::CandadoDeProcesos() {
  prioridad_ = GetThreadPriority(GetCurrentThread());
  if (prioridad_ != THREAD_PRIORITY_ERROR_RETURN && prioridad_ < THREAD_PRIORITY_NORMAL) {
    cambiada_ = SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL) != 0;
  }
  candado_ = std::unique_lock<std::mutex>(candado_para_crear_procesos());
}

CandadoDeProcesos::~CandadoDeProcesos() {
  if (candado_.owns_lock()) {
    candado_.unlock();
  }
  if (cambiada_) {
    SetThreadPriority(GetCurrentThread(), prioridad_);
  }
}

DWORD bandera_de_solo_escritura(DWORD version_mayor) {
  return version_mayor < static_cast<DWORD>(6) ? static_cast<DWORD>(0x4) : static_cast<DWORD>(WRITE_RESTRICTED);
}

bool restringe_solo_la_escritura(HANDLE token) {
  HANDLE copia = nullptr;
  if (DuplicateToken(token, SecurityIdentification, &copia) == 0) {
    return false;
  }
  const Manija imitacion(copia);
  DWORD largo = 0;
  if (GetTokenInformation(token, TokenUser, nullptr, 0, &largo) != 0 ||
      GetLastError() != static_cast<DWORD>(ERROR_INSUFFICIENT_BUFFER)) {
    return false;
  }
  if (largo < sizeof(TOKEN_USER) || largo > static_cast<DWORD>(4096)) {
    return false;
  }
  std::vector<BYTE> datos(largo);
  if (GetTokenInformation(token, TokenUser, datos.data(), largo, &largo) == 0) {
    return false;
  }
  const PSID usuario = reinterpret_cast<const TOKEN_USER*>(datos.data())->User.Sid;
  if (IsValidSid(usuario) == 0) {
    return false;
  }
  std::vector<BYTE> lista(sizeof(ACL) + sizeof(ACCESS_ALLOWED_ACE) + GetLengthSid(usuario));
  if (InitializeAcl(reinterpret_cast<PACL>(lista.data()), static_cast<DWORD>(lista.size()), ACL_REVISION) == 0) {
    return false;
  }
  if (AddAccessAllowedAce(reinterpret_cast<PACL>(lista.data()), ACL_REVISION, FILE_ALL_ACCESS, usuario) == 0) {
    return false;
  }
  SECURITY_DESCRIPTOR descriptor{};
  if (InitializeSecurityDescriptor(&descriptor, SECURITY_DESCRIPTOR_REVISION) == 0) {
    return false;
  }
  if (SetSecurityDescriptorDacl(&descriptor, TRUE, reinterpret_cast<PACL>(lista.data()), FALSE) == 0) {
    return false;
  }
  if (SetSecurityDescriptorOwner(&descriptor, usuario, FALSE) == 0) {
    return false;
  }
  if (SetSecurityDescriptorGroup(&descriptor, usuario, FALSE) == 0) {
    return false;
  }
  GENERIC_MAPPING mapa = {FILE_GENERIC_READ, FILE_GENERIC_WRITE, FILE_GENERIC_EXECUTE, FILE_ALL_ACCESS};
  const auto permite = [&](DWORD pedido) -> bool {
    PRIVILEGE_SET privilegios{};
    DWORD largo_privilegios = sizeof(privilegios);
    DWORD dado = 0;
    BOOL estado = FALSE;
    if (AccessCheck(&descriptor, imitacion.get(), pedido, &mapa, &privilegios, &largo_privilegios, &dado, &estado) ==
        0) {
      return false;
    }
    return estado != FALSE;
  };
  return permite(FILE_READ_DATA) && !permite(FILE_WRITE_DATA);
}

std::wstring argumento_con_comillas(const std::wstring& argumento) {
  std::wstring resultado = L"\"";
  std::size_t barras = 0;
  for (const wchar_t letra : argumento) {
    if (letra == L'\\') {
      ++barras;
    } else if (letra == L'"') {
      resultado.append(barras * 2 + 1, L'\\');
      resultado.push_back(L'"');
      barras = 0;
    } else {
      resultado.append(barras, L'\\');
      resultado.push_back(letra);
      barras = 0;
    }
  }
  resultado.append(barras * 2, L'\\');
  resultado.push_back(L'"');
  return resultado;
}

bool se_puede_armar_la_caja() {
  const Manija token = token_de_la_caja();
  const Manija puerto = manija(CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0, 1));
  if (!token || !puerto) {
    return false;
  }
  const Manija trabajo = trabajo_de_la_caja(0, puerto.get());
  if (!trabajo) {
    return false;
  }
  BOOL en_trabajo = FALSE;
  if (!IsProcessInJob(GetCurrentProcess(), nullptr, &en_trabajo)) {
    return false;
  }
  if (en_trabajo == FALSE || es_windows_8_o_mas()) {
    return true;
  }
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION actual{};
  if (QueryInformationJobObject(nullptr, JobObjectExtendedLimitInformation, &actual, sizeof(actual), nullptr) == 0) {
    return false;
  }
  return (actual.BasicLimitInformation.LimitFlags &
          (JOB_OBJECT_LIMIT_BREAKAWAY_OK | JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK)) != 0;
}

bool como_la_caja(const std::function<bool()>& hacer) {
  const Manija token = token_de_la_caja();
  if (!token || ImpersonateLoggedOnUser(token.get()) == 0) {
    return false;
  }
  struct Volver {
    ~Volver() { RevertToSelf(); }
  } volver;
  return hacer();
}

std::wstring nombre_al_azar(const std::wstring& prefijo) {
  std::array<unsigned char, 8> azar{};
  if (cifrado::aleatorio(nullptr, azar.data(), azar.size()) != 0) {
    return std::wstring();
  }
  std::wstring nombre = prefijo;
  const wchar_t hex[] = L"0123456789abcdef";
  for (const unsigned char b : azar) {
    nombre.push_back(hex[(b >> 4) & 0x0F]);
    nombre.push_back(hex[b & 0x0F]);
  }
  return nombre;
}

namespace {

constexpr DWORD kInicioExtendido = 0x00080000;
constexpr DWORD_PTR kListaDeManijas = 0x00020002;
constexpr DWORD_PTR kPoliticaDeMitigacion = 0x00020007;
constexpr DWORD_PTR kCapacidadesDeSeguridad = 0x00020009;
constexpr DWORD64 kPreferirSystem32 = 0x1ull << 60;
constexpr DWORD64 kSinImagenesDeIntegridadBaja = 0x1ull << 56;
constexpr std::size_t kMaximoEntrada = 1u << 20;
constexpr DWORD kPausaMs = 50;
constexpr int kPrioridadDeMemoria = 0;
constexpr int kAhorroDeEnergia = 4;

using ListaCruda = void*;

struct InicioExtendido {
  STARTUPINFOW inicio;
  void* atributos;
};

struct CapacidadesDeSeguridad {
  PSID contenedor;
  SID_AND_ATTRIBUTES* capacidades;
  DWORD cuantas;
  DWORD reservado;
};

bool leer_lo_que_hay(HANDLE cano, std::string& destino, std::size_t maximo, bool& desbordo) {
  bool leyo = false;
  for (;;) {
    DWORD disponibles = 0;
    if (PeekNamedPipe(cano, nullptr, 0, nullptr, &disponibles, nullptr) == 0) {
      return leyo;
    }
    if (disponibles == 0) {
      return leyo;
    }
    if (destino.size() + disponibles > maximo) {
      desbordo = true;
      return leyo;
    }
    const std::size_t antes = destino.size();
    destino.resize(antes + disponibles);
    DWORD leidos = 0;
    if (ReadFile(cano, &destino[antes], disponibles, &leidos, nullptr) == 0) {
      destino.resize(antes);
      return leyo;
    }
    destino.resize(antes + leidos);
    leyo = leyo || (leidos > 0);
    if (leidos == 0) {
      return leyo;
    }
  }
}

bool hubo_aviso_de_memoria(HANDLE puerto) {
  bool hubo = false;
  for (;;) {
    DWORD mensaje = 0;
    ULONG_PTR clave = 0;
    LPOVERLAPPED dato = nullptr;
    if (GetQueuedCompletionStatus(puerto, &mensaje, &clave, &dato, 0) == 0) {
      break;
    }
    if (mensaje == JOB_OBJECT_MSG_PROCESS_MEMORY_LIMIT ||
        mensaje == JOB_OBJECT_MSG_JOB_MEMORY_LIMIT) {
      hubo = true;
    }
  }
  return hubo;
}

class ListaDeAtributos {
 public:
  ListaDeAtributos(HANDLE* manijas, DWORD cantidad, DWORD64* mitigacion, CapacidadesDeSeguridad* capacidades) {
    HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
    if (kernel == nullptr) {
      return;
    }
    using FuncionInicializar = BOOL(WINAPI*)(ListaCruda, DWORD, DWORD, PSIZE_T);
    using FuncionActualizar = BOOL(WINAPI*)(ListaCruda, DWORD, DWORD_PTR, PVOID, SIZE_T, PVOID, PSIZE_T);
    using FuncionSoltar = void(WINAPI*)(ListaCruda);

    FuncionInicializar inicializar = reinterpret_cast<FuncionInicializar>(
        GetProcAddress(kernel, "InitializeProcThreadAttributeList"));
    FuncionActualizar actualizar = reinterpret_cast<FuncionActualizar>(
        GetProcAddress(kernel, "UpdateProcThreadAttribute"));
    FuncionSoltar soltar = reinterpret_cast<FuncionSoltar>(
        GetProcAddress(kernel, "DeleteProcThreadAttributeList"));

    if (inicializar == nullptr || actualizar == nullptr || soltar == nullptr) {
      return;
    }

    const DWORD atributos = 1u + (mitigacion != nullptr ? 1u : 0u) + (capacidades != nullptr ? 1u : 0u);
    SIZE_T tamano = 0;
    inicializar(nullptr, atributos, 0, &tamano);
    if (tamano == 0) {
      return;
    }
    memoria_.resize(tamano);

    ListaCruda lista = memoria_.data();
    if (inicializar(lista, atributos, 0, &tamano) == 0) {
      memoria_.clear();
      return;
    }

    soltar_ = soltar;

    if (actualizar(lista, 0, kListaDeManijas, manijas,
                   cantidad * sizeof(HANDLE), nullptr, nullptr) == 0) {
      return;
    }
    if (mitigacion != nullptr &&
        actualizar(lista, 0, kPoliticaDeMitigacion, mitigacion,
                   sizeof(DWORD64), nullptr, nullptr) == 0) {
      return;
    }
    if (capacidades != nullptr &&
        actualizar(lista, 0, kCapacidadesDeSeguridad, capacidades, sizeof(CapacidadesDeSeguridad), nullptr, nullptr) ==
            0) {
      return;
    }

    lista_ = true;
  }

  ~ListaDeAtributos() {
    if (soltar_ != nullptr) {
      soltar_(memoria_.data());
    }
  }

  ListaDeAtributos(const ListaDeAtributos&) = delete;
  ListaDeAtributos& operator=(const ListaDeAtributos&) = delete;

  ListaCruda get() const {
    return lista_ ? static_cast<ListaCruda>(const_cast<std::uint8_t*>(memoria_.data())) : nullptr;
  }

 private:
  std::vector<std::uint8_t> memoria_;
  bool lista_ = false;
  void(WINAPI* soltar_)(ListaCruda) = nullptr;
};

void bajar_prioridad_de_memoria_y_energia(HANDLE proceso) {
  HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
  if (kernel == nullptr) {
    return;
  }
  using FuncionFijar = BOOL(WINAPI*)(HANDLE, int, void*, DWORD);
  FuncionFijar fijar = reinterpret_cast<FuncionFijar>(
      GetProcAddress(kernel, "SetProcessInformation"));
  if (fijar == nullptr) {
    return;
  }

  ULONG memoria_baja = 2;
  fijar(proceso, kPrioridadDeMemoria, &memoria_baja, sizeof(memoria_baja));

  struct {
    ULONG version;
    ULONG control;
    ULONG estado;
  } energia{1, 1, 1};
  fijar(proceso, kAhorroDeEnergia, &energia, sizeof(energia));
}

}

ResultadoDeCaja correr_en_caja(const PedidoDeCaja& pedido, const std::atomic<bool>* cancelar) {
  ResultadoDeCaja resultado;

  if (pedido.entrada.size() > kMaximoEntrada || pedido.programa.empty() || pedido.carpeta_escribible.empty()) {
    return resultado;
  }

  std::vector<BYTE> contenedor = pedido.con_internet ? sid_del_contenedor() : std::vector<BYTE>();
  if (!permitir_escritura(pedido.carpeta_escribible, contenedor)) {
    resultado.fin = FinDeCaja::sin_caja;
    return resultado;
  }
  if (!contenedor.empty()) {
    permitir_lectura(pedido.programa.substr(0, pedido.programa.find_last_of(L'\\')), contenedor);
    permitir_lectura(pedido.carpeta_de_trabajo, contenedor);
  }

  const Manija token = token_de_la_caja();
  const Manija puerto = manija(CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0, 1));
  const Manija trabajo = puerto ? trabajo_de_la_caja(pedido.techo_de_memoria, puerto.get()) : Manija();
  EscritorioDeLaCaja escritorio;
  if (!token || !trabajo || !escritorio.listo()) {
    resultado.fin = FinDeCaja::sin_caja;
    return resultado;
  }

  HANDLE hEntradaLectura = nullptr;
  HANDLE hEntradaEscritura = nullptr;
  if (CreatePipe(&hEntradaLectura, &hEntradaEscritura, nullptr, static_cast<DWORD>(pedido.entrada.size() + 4096)) ==
      0) {
    return resultado;
  }
  Manija entrada_hijo(hEntradaLectura);
  Manija entrada_nuestra(hEntradaEscritura);
  if (!entrada_hijo || !entrada_nuestra) {
    return resultado;
  }

  HANDLE hSalidaLectura = nullptr;
  HANDLE hSalidaEscritura = nullptr;
  if (CreatePipe(&hSalidaLectura, &hSalidaEscritura, nullptr, 65536) == 0) {
    return resultado;
  }
  Manija salida_nuestra(hSalidaLectura);
  Manija salida_hijo(hSalidaEscritura);
  if (!salida_nuestra || !salida_hijo) {
    return resultado;
  }

  HANDLE hErroresLectura = nullptr;
  HANDLE hErroresEscritura = nullptr;
  if (CreatePipe(&hErroresLectura, &hErroresEscritura, nullptr, 65536) == 0) {
    return resultado;
  }
  Manija errores_nuestra(hErroresLectura);
  Manija errores_hijo(hErroresEscritura);
  if (!errores_nuestra || !errores_hijo) {
    return resultado;
  }

  if (pedido.entrada.size() > 0) {
    DWORD escritos = 0;
    if (WriteFile(entrada_nuestra.get(), pedido.entrada.bytes().data(), static_cast<DWORD>(pedido.entrada.size()),
                  &escritos, nullptr) == 0 ||
        escritos != pedido.entrada.size()) {
      return resultado;
    }
  }
  entrada_nuestra.reset();

  std::wstring linea = argumento_con_comillas(pedido.programa);
  for (const auto& arg : pedido.argumentos) {
    linea += L' ';
    linea += argumento_con_comillas(arg);
  }
  std::wstring entorno = entorno_de_la_caja(pedido.carpeta_escribible, !contenedor.empty());

  BOOL en_trabajo = FALSE;
  IsProcessInJob(GetCurrentProcess(), nullptr, &en_trabajo);
  const bool windows10 = version_de_windows().mayor >= 10;

  BYTE internet[] = {1, 2, 0, 0, 0, 0, 0, 15, 3, 0, 0, 0, 1, 0, 0, 0};
  SID_AND_ATTRIBUTES capacidad = {internet, SE_GROUP_ENABLED};
  CapacidadesDeSeguridad capacidades{contenedor.data(), &capacidad, 1, 0};

  PROCESS_INFORMATION info{};
  bool creado = false;
  DWORD error = 0;
  {
    const CandadoDeProcesos candado;
    HANDLE heredables[3] = {entrada_hijo.get(), salida_hijo.get(), errores_hijo.get()};
    bool heredables_listos = true;
    for (int i = 0; i < 3; ++i) {
      if (SetHandleInformation(heredables[i], HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT) == 0) {
        heredables_listos = false;
        break;
      }
    }

    if (heredables_listos) {
      for (int intento = 0; intento < 2; ++intento) {
        const bool usar_mitigacion = (intento == 0) && windows10;
        const bool usar_breakaway = (intento == 0) && en_trabajo != FALSE;
        DWORD64 politica = kPreferirSystem32 | kSinImagenesDeIntegridadBaja;
        ListaDeAtributos lista(heredables, 3, usar_mitigacion ? &politica : nullptr,
                               contenedor.empty() ? nullptr : &capacidades);

        InicioExtendido inicio{};
        inicio.inicio.cb = sizeof(STARTUPINFOW);
        inicio.inicio.dwFlags = STARTF_USESTDHANDLES;
        inicio.inicio.hStdInput = heredables[0];
        inicio.inicio.hStdOutput = heredables[1];
        inicio.inicio.hStdError = heredables[2];
        inicio.inicio.lpDesktop = escritorio.nombre();
        if (lista.get() != nullptr) {
          inicio.atributos = lista.get();
          inicio.inicio.cb = sizeof(InicioExtendido);
        }

        const DWORD banderas = CREATE_SUSPENDED | DETACHED_PROCESS | CREATE_UNICODE_ENVIRONMENT |
                               (pedido.prioridad_baja ? BELOW_NORMAL_PRIORITY_CLASS : 0) |
                               (lista.get() != nullptr ? kInicioExtendido : 0) |
                               (usar_breakaway ? CREATE_BREAKAWAY_FROM_JOB : 0);

        const UINT modo = SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
        creado = CreateProcessAsUserW(token.get(), pedido.programa.c_str(), &linea[0], nullptr, nullptr, TRUE,
                                      banderas, &entorno[0],
                                      pedido.carpeta_de_trabajo.empty() ? nullptr : pedido.carpeta_de_trabajo.c_str(),
                                      &inicio.inicio, &info) != 0;
        error = creado ? 0 : GetLastError();
        SetErrorMode(modo);

        if (creado) {
          break;
        }
      }
    }

    for (int i = 0; i < 3; ++i) {
      SetHandleInformation(heredables[i], HANDLE_FLAG_INHERIT, 0);
    }
  }

  entrada_hijo.reset();
  salida_hijo.reset();
  errores_hijo.reset();

  if (!creado) {
    resultado.fin = (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND || error == ERROR_BAD_EXE_FORMAT ||
                     error == 0)
                        ? FinDeCaja::no_arranco
                        : FinDeCaja::sin_caja;
    return resultado;
  }

  const Manija proceso(info.hProcess);
  Manija hilo(info.hThread);

  if (AssignProcessToJobObject(trabajo.get(), proceso.get()) == 0) {
    TerminateProcess(proceso.get(), 1);
    WaitForSingleObject(proceso.get(), 5000);
    resultado.fin = FinDeCaja::sin_caja;
    return resultado;
  }

  bajar_prioridad_de_memoria_y_energia(proceso.get());

  if (ResumeThread(hilo.get()) == static_cast<DWORD>(-1)) {
    TerminateJobObject(trabajo.get(), 1);
    WaitForSingleObject(proceso.get(), 5000);
    resultado.fin = FinDeCaja::sin_caja;
    return resultado;
  }
  hilo.reset();

  const DWORD inicio = GetTickCount();
  const auto limite = static_cast<std::uint64_t>(pedido.tiempo_maximo.count());
  bool memoria = false;
  bool desbordo = false;
  FinDeCaja fin = FinDeCaja::termino;

  for (;;) {
    const bool leyo_salida = leer_lo_que_hay(salida_nuestra.get(), resultado.salida, pedido.maximo_salida, desbordo);
    const bool leyo_errores =
        leer_lo_que_hay(errores_nuestra.get(), resultado.errores, pedido.maximo_errores, desbordo);
    memoria = hubo_aviso_de_memoria(puerto.get()) || memoria;

    if (desbordo) {
      fin = FinDeCaja::salida_demasiado_larga;
      break;
    }

    if (WaitForSingleObject(proceso.get(), 0) == WAIT_OBJECT_0) {
      leer_lo_que_hay(salida_nuestra.get(), resultado.salida, pedido.maximo_salida, desbordo);
      leer_lo_que_hay(errores_nuestra.get(), resultado.errores, pedido.maximo_errores, desbordo);
      if (desbordo) {
        fin = FinDeCaja::salida_demasiado_larga;
      }
      break;
    }

    if (cancelar != nullptr && cancelar->load()) {
      fin = FinDeCaja::cancelado;
      break;
    }

    if (pedido.seguir && !pedido.seguir()) {
      fin = FinDeCaja::cancelado;
      break;
    }

    if (static_cast<std::uint64_t>(GetTickCount() - inicio) >= limite) {
      fin = FinDeCaja::tiempo;
      break;
    }

    if (!leyo_salida && !leyo_errores) {
      WaitForSingleObject(proceso.get(), kPausaMs);
    }
  }

  if (fin != FinDeCaja::termino) {
    TerminateJobObject(trabajo.get(), 1);
    WaitForSingleObject(proceso.get(), 5000);
    resultado.fin = fin;
    return resultado;
  }

  DWORD codigo = 0;
  GetExitCodeProcess(proceso.get(), &codigo);
  resultado.codigo = codigo;
  memoria = hubo_aviso_de_memoria(puerto.get()) || memoria;
  resultado.fin = memoria ? FinDeCaja::memoria : (codigo >= 0xC0000000u ? FinDeCaja::se_cayo : FinDeCaja::termino);
  return resultado;
}

}
