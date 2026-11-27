#include "common/antivirus/antivirus.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

struct IUnknown;

#include <windows.h>
#include <sddl.h>
#include <winternl.h>

#include "common/archivos.h"

namespace ventrik {
bool es_windows_xp();
}

namespace ventrik::antivirus {
namespace {

struct GuardiaDeArchivo {
  HANDLE h;
  explicit GuardiaDeArchivo(HANDLE manija) : h(manija) {}
  ~GuardiaDeArchivo() {
    if (h != INVALID_HANDLE_VALUE) {
      CloseHandle(h);
    }
  }
  GuardiaDeArchivo(const GuardiaDeArchivo&) = delete;
  GuardiaDeArchivo& operator=(const GuardiaDeArchivo&) = delete;
};

constexpr std::chrono::minutes kEsperaDelCandado{5};
constexpr DWORD kPausaDeEsperaMs = 500;

std::uint64_t ahora_en_ms_del_sistema() {
  FILETIME ft{};
  GetSystemTimeAsFileTime(&ft);
  ULARGE_INTEGER u{};
  u.LowPart = ft.dwLowDateTime;
  u.HighPart = ft.dwHighDateTime;
  const std::uint64_t base = 116444736000000000ull;
  return u.QuadPart >= base ? (u.QuadPart - base) / 10000ull : 0ull;
}

protocolo::EstadoAntivirus estado_de_problema_programas(Problema p) {
  switch (p) {
    case Problema::ninguno:
      return protocolo::EstadoAntivirus::listo;
    case Problema::falta:
      return protocolo::EstadoAntivirus::falta;
    case Problema::huella_distinta:
    case Problema::sobra_archivo:
      return protocolo::EstadoAntivirus::huella_distinta;
    default:
      return protocolo::EstadoAntivirus::falta;
  }
}

bool esperar_recurso(const std::function<bool()>& libre, std::chrono::minutes espera,
                     const std::function<bool()>& cortar) {
  if (libre()) {
    return true;
  }
  const DWORD inicio = GetTickCount();
  const std::uint64_t tope_ms = static_cast<std::uint64_t>(espera.count()) * 60000ull;
  for (;;) {
    if (static_cast<std::uint64_t>(GetTickCount() - inicio) >= tope_ms) {
      return libre();
    }
    if (cortar && cortar()) {
      return false;
    }
    Sleep(kPausaDeEsperaMs);
    if (libre()) {
      return true;
    }
  }
}

std::string lista_para_clamscan(const std::vector<std::wstring>& rutas_ascii) {
  std::string lista;
  for (const std::wstring& ruta : rutas_ascii) {
    for (wchar_t c : ruta) {
      lista.push_back(static_cast<char>(c));
    }
    lista.push_back('\n');
  }
  return lista;
}

bool leer_archivo_entero(const std::wstring& ruta, std::vector<std::uint8_t>& fuera,
                         std::uint64_t tope = kMaximoBytesBase) {
  GuardiaDeArchivo g(
      CreateFileW(ruta.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
  if (g.h == INVALID_HANDLE_VALUE) {
    return false;
  }
  LARGE_INTEGER t{};
  if (GetFileSizeEx(g.h, &t) == 0 || t.QuadPart < 0 || static_cast<std::uint64_t>(t.QuadPart) > tope) {
    return false;
  }
  fuera.resize(static_cast<std::size_t>(t.QuadPart));
  std::size_t leido = 0;
  while (leido < fuera.size()) {
    const DWORD pedir = static_cast<DWORD>(std::min<std::size_t>(fuera.size() - leido, 1u << 20));
    DWORD leidos = 0;
    if (ReadFile(g.h, fuera.data() + leido, pedir, &leidos, nullptr) == 0 || leidos == 0) {
      return false;
    }
    leido += static_cast<std::size_t>(leidos);
  }
  return true;
}

std::string a_utf8_simple(const std::wstring& s) {
  std::string out;
  out.reserve(s.size());
  for (wchar_t c : s) {
    out.push_back(static_cast<unsigned>(c) <= 0x7F ? static_cast<char>(c) : '?');
  }
  return out;
}

bool es_punto_o_puntos(const WIN32_FIND_DATAW& dato) {
  const std::wstring nombre = dato.cFileName;
  return nombre == L"." || nombre == L"..";
}

constexpr std::size_t kTechoDeRuta = 1024;
constexpr int kTemporalesViejos = 8;
constexpr std::size_t kTopeDentroDelUltimo = 16;

bool es_carpeta_de_verdad(DWORD atributos) {
  return atributos != INVALID_FILE_ATTRIBUTES &&
         (atributos & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) == FILE_ATTRIBUTE_DIRECTORY;
}

bool borrar_entrada(const std::wstring& ruta, DWORD atributos) {
  if ((atributos & FILE_ATTRIBUTE_READONLY) != 0) {
    SetFileAttributesW(ruta.c_str(), FILE_ATTRIBUTE_NORMAL);
  }
  return (atributos & FILE_ATTRIBUTE_DIRECTORY) != 0 ? RemoveDirectoryW(ruta.c_str()) != 0
                                                     : DeleteFileW(ruta.c_str()) != 0;
}

bool como_ventrik(const std::function<void()>& hacer) {
  HANDLE caja = nullptr;
  if (OpenThreadToken(GetCurrentThread(), TOKEN_IMPERSONATE, TRUE, &caja) == 0) {
    return false;
  }
  const Manija token(caja);
  if (RevertToSelf() == 0) {
    return false;
  }
  bool volvio = false;
  {
    const auto volver = gsl::finally([&volvio, &token]() { volvio = SetThreadToken(nullptr, token.get()) != 0; });
    hacer();
  }
  return volvio;
}

std::size_t contar_entradas(const std::wstring& carpeta, std::size_t tope) {
  WIN32_FIND_DATAW dato{};
  const HANDLE buscador = FindFirstFileW(con_prefijo_largo(carpeta + L"\\*").c_str(), &dato);
  if (buscador == INVALID_HANDLE_VALUE) {
    return tope;
  }
  const std::unique_ptr<void, decltype(&FindClose)> cerrar(buscador, &FindClose);
  std::size_t cuantas = 0;
  do {
    cuantas += es_punto_o_puntos(dato) ? 0u : 1u;
  } while (cuantas < tope && FindNextFileW(buscador, &dato) != 0);
  return cuantas;
}

bool vaciar_como_la_caja(const std::wstring& raiz, const std::wstring& apartado, std::size_t techo) {
  const DWORD de_la_raiz = GetFileAttributesW(raiz.c_str());
  if (!es_carpeta_de_verdad(de_la_raiz)) {
    return false;
  }
  if ((de_la_raiz & FILE_ATTRIBUTE_READONLY) != 0) {
    SetFileAttributesW(raiz.c_str(), FILE_ATTRIBUTE_NORMAL);
  }
  bool seguir = true;
  const auto con_arreglo = [&seguir, &raiz](const std::wstring& ruta, const auto& hacer) {
    if (hacer()) {
      return true;
    }
    seguir = como_ventrik([&raiz, &ruta]() { devolver_a_la_caja(raiz, ruta); });
    return seguir && hacer();
  };
  struct Pendiente {
    std::wstring ruta;
    DWORD atributos;
    bool abierta;
  };
  std::vector<Pendiente> pila{Pendiente{raiz, 0, false}};
  std::size_t vistas = 0;
  while (!pila.empty() && seguir) {
    const Pendiente actual = pila.back();
    if (actual.abierta) {
      pila.pop_back();
      if (!pila.empty()) {
        con_arreglo(actual.ruta, [&actual]() { return borrar_entrada(actual.ruta, actual.atributos); });
      }
      continue;
    }
    pila.back().abierta = true;
    WIN32_FIND_DATAW dato{};
    HANDLE buscador = INVALID_HANDLE_VALUE;
    const auto buscar = [&actual, &dato, &buscador]() {
      buscador = FindFirstFileW((actual.ruta + L"\\*").c_str(), &dato);
      return buscador != INVALID_HANDLE_VALUE;
    };
    if (pila.size() == 1 ? !buscar() : !con_arreglo(actual.ruta, buscar)) {
      continue;
    }
    const std::unique_ptr<void, decltype(&FindClose)> cerrar(buscador, &FindClose);
    bool bien = true;
    do {
      if (es_punto_o_puntos(dato)) {
        continue;
      }
      std::wstring ruta = actual.ruta + L"\\" + dato.cFileName;
      const DWORD atributos = dato.dwFileAttributes;
      const bool carpeta = es_carpeta_de_verdad(atributos);
      bien = ++vistas <= techo;
      if (bien && carpeta && ruta.size() > kTechoDeRuta) {
        const std::wstring arriba = raiz + L"\\" + apartado + std::to_wstring(vistas);
        bien = con_arreglo(ruta, [&ruta, &arriba]() { return MoveFileExW(ruta.c_str(), arriba.c_str(), 0) != 0; });
        ruta = arriba;
      }
      if (bien && carpeta) {
        pila.push_back(Pendiente{ruta, atributos, false});
      } else if (bien) {
        con_arreglo(ruta, [&ruta, atributos]() { return borrar_entrada(ruta, atributos); });
      }
    } while (bien && seguir && FindNextFileW(buscador, &dato) != 0);
    if (!bien) {
      return false;
    }
  }
  return seguir && contar_entradas(raiz, 1) == 0;
}

bool preparar_temporal(const std::wstring& trabajo) {
  const std::wstring tmp = trabajo + L"\\tmp";
  for (int i = 1; i <= kTemporalesViejos; ++i) {
    const std::wstring viejo = con_prefijo_largo(tmp + L"-" + std::to_wstring(i));
    if (GetFileAttributesW(viejo.c_str()) != INVALID_FILE_ATTRIBUTES) {
      vaciar_arbol(viejo);
      RemoveDirectoryW(viejo.c_str());
    }
  }
  if (!crear_carpetas(tmp)) {
    return false;
  }
  if (vaciar_arbol(tmp)) {
    return true;
  }
  const std::wstring azar = nombre_al_azar(L"~");
  for (int i = 1; i <= kTemporalesViejos; ++i) {
    const std::wstring viejo = con_prefijo_largo(tmp + L"-" + std::to_wstring(i));
    const DWORD atributos = GetFileAttributesW(viejo.c_str());
    const bool libre = atributos == INVALID_FILE_ATTRIBUTES;
    if (libre || (i == kTemporalesViejos && !azar.empty() && es_carpeta_de_verdad(atributos) &&
                  contar_entradas(viejo, kTopeDentroDelUltimo) < kTopeDentroDelUltimo)) {
      return MoveFileExW(con_prefijo_largo(tmp).c_str(), (libre ? viejo : viejo + L"\\" + azar).c_str(), 0) != 0 &&
             crear_carpetas(tmp) && vaciar_arbol(tmp);
    }
  }
  return false;
}

}

void devolver_a_la_caja(const std::wstring& raiz, const std::wstring& ruta) {
  using Abrir = LONG(NTAPI*)(HANDLE*, ACCESS_MASK, OBJECT_ATTRIBUTES*, IO_STATUS_BLOCK*, ULONG, ULONG);
  using Consultar = LONG(NTAPI*)(HANDLE, IO_STATUS_BLOCK*, void*, ULONG, int);
  const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
  const auto abrir = ntdll != nullptr ? reinterpret_cast<Abrir>(GetProcAddress(ntdll, "NtOpenFile")) : nullptr;
  const auto consultar =
      ntdll != nullptr ? reinterpret_cast<Consultar>(GetProcAddress(ntdll, "NtQueryInformationFile")) : nullptr;
  const bool vista = !es_windows_xp();
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  if (abrir == nullptr || consultar == nullptr || raiz.rfind(L"\\\\?\\", 0) != 0 ||
      ruta.compare(0, raiz.size() + 1, raiz + L"\\") != 0 ||
      ConvertStringSecurityDescriptorToSecurityDescriptorW(vista ? L"D:(A;;FA;;;WD)S:(ML;;NW;;;LW)" : L"D:(A;;FA;;;WD)",
                                                           SDDL_REVISION_1, &descriptor, nullptr) == 0) {
    return;
  }
  const std::unique_ptr<void, decltype(&LocalFree)> liberar(descriptor, &LocalFree);
  const auto abrir_en = [abrir](HANDLE arriba, std::wstring nombre, ACCESS_MASK acceso) {
    const auto bytes = static_cast<USHORT>(nombre.size() * sizeof(wchar_t));
    UNICODE_STRING u{bytes, bytes, &nombre[0]};
    OBJECT_ATTRIBUTES objeto{sizeof(OBJECT_ATTRIBUTES), arriba, &u, OBJ_CASE_INSENSITIVE, nullptr, nullptr};
    HANDLE h = nullptr;
    IO_STATUS_BLOCK estado{};
    const bool bien =
        abrir(&h, acceso, &objeto, &estado, FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_OPEN_REPARSE_POINT) >= 0;
    return Manija(bien ? h : nullptr);
  };
  Manija arriba = abrir_en(nullptr, L"\\??\\" + raiz.substr(4), FILE_READ_ATTRIBUTES);
  std::size_t desde = raiz.size() + 1;
  for (std::size_t barra = ruta.find(L'\\', desde); arriba && barra != std::wstring::npos;
       barra = ruta.find(L'\\', desde)) {
    Manija tramo = abrir_en(arriba.get(), ruta.substr(desde, barra - desde), FILE_READ_ATTRIBUTES);
    struct {
      LARGE_INTEGER tiempos[4];
      ULONG atributos;
    } basica{};
    IO_STATUS_BLOCK estado{};
    const bool comun = tramo && consultar(tramo.get(), &estado, &basica, static_cast<ULONG>(sizeof(basica)), 4) >= 0 &&
                       (basica.atributos & FILE_ATTRIBUTE_REPARSE_POINT) == 0;
    arriba = comun ? std::move(tramo) : Manija();
    desde = barra + 1;
  }
  for (const DWORD dueno : {static_cast<DWORD>(WRITE_OWNER), static_cast<DWORD>(0)}) {
    const Manija h = arriba ? abrir_en(arriba.get(), ruta.substr(desde), WRITE_DAC | dueno) : Manija();
    if (h) {
      struct {
        LARGE_INTEGER reservado;
        LARGE_INTEGER fin;
        ULONG enlaces;
        BOOLEAN borrando;
        BOOLEAN carpeta;
      } info{};
      IO_STATUS_BLOCK estado{};
      if (consultar(h.get(), &estado, &info, static_cast<ULONG>(sizeof(info)), 5) >= 0 && info.enlaces == 1) {
        const DWORD que = static_cast<DWORD>(DACL_SECURITY_INFORMATION) |
                          (vista && dueno != 0 ? static_cast<DWORD>(LABEL_SECURITY_INFORMATION) : 0u);
        SetKernelObjectSecurity(h.get(), que, descriptor);
      }
      return;
    }
  }
}

std::wstring con_prefijo_largo(const std::wstring& ruta) {
  if (ruta.rfind(L"\\\\?\\", 0) == 0) {
    return ruta;
  }
  const std::wstring completa = ruta_completa(ruta);
  return completa.rfind(L"\\\\", 0) == 0 ? L"\\\\?\\UNC\\" + completa.substr(2) : L"\\\\?\\" + completa;
}

bool vaciar_arbol(const std::wstring& carpeta, std::size_t techo) {
  const std::wstring raiz = con_prefijo_largo(carpeta);
  const std::wstring apartado = nombre_al_azar(L"~");
  return !apartado.empty() &&
         como_la_caja([&raiz, &apartado, techo]() { return vaciar_como_la_caja(raiz, apartado, techo); });
}

Entorno entorno_de_la_pc(std::function<bool()> alguien_en_la_voz) {
  Entorno e;
  e.memoria_libre = []() -> std::uint64_t {
    MEMORYSTATUSEX m{};
    m.dwLength = sizeof(m);
    return GlobalMemoryStatusEx(&m) == 0 ? 0ull : m.ullAvailPhys;
  };
  e.memoria_total = []() -> std::uint64_t {
    MEMORYSTATUSEX m{};
    m.dwLength = sizeof(m);
    return GlobalMemoryStatusEx(&m) == 0 ? 0ull : m.ullTotalPhys;
  };
  e.nucleos = []() -> unsigned {
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    return si.dwNumberOfProcessors == 0 ? 1u : static_cast<unsigned>(si.dwNumberOfProcessors);
  };
  e.ahora_ms = []() -> std::uint64_t { return ahora_en_ms_del_sistema(); };
  e.alguien_en_la_voz = alguien_en_la_voz ? std::move(alguien_en_la_voz) : []() -> bool { return false; };
  e.espacio_libre = [](const std::wstring& carpeta) -> std::uint64_t {
    ULARGE_INTEGER libres{};
    return GetDiskFreeSpaceExW(carpeta.c_str(), &libres, nullptr, nullptr) == 0 ? 0ull : libres.QuadPart;
  };
  return e;
}

namespace {

constexpr std::uint64_t kReservaDeDisco = 1024ull * 1024 * 1024;
constexpr DWORD kCadaCuantoMirarElDisco = 250;

class ClamavReal final : public Antivirus {
 public:
  ClamavReal(Opciones opciones, Entorno entorno) : opciones_(std::move(opciones)), entorno_(std::move(entorno)) {}
  Problema analizar(const std::vector<ArchivoAAnalizar>& tanda, std::vector<Resultado>& resultados) override;
  protocolo::EstadoAntivirus estado() override;
  std::uint64_t fecha_de_la_base_ms() override;

 private:
  std::optional<SalidaDeClamscan> correr_clamscan(const std::vector<std::wstring>& rutas_ascii,
                                                  std::uint64_t bytes_total, Problema& problema);
  Opciones opciones_;
  Entorno entorno_;
  std::uint64_t fecha_base_ms_ = 0;
};

std::optional<SalidaDeClamscan> ClamavReal::correr_clamscan(const std::vector<std::wstring>& rutas_ascii,
                                                           std::uint64_t bytes_total, Problema& problema) {
  problema = Problema::ninguno;
  const std::wstring temporal = opciones_.carpeta_trabajo + L"\\tmp";
  if (!preparar_temporal(opciones_.carpeta_trabajo)) {
    problema = Problema::fallo;
    return std::nullopt;
  }
  const std::wstring lista_ruta = opciones_.carpeta_trabajo + L"\\lista.txt";
  const std::string contenido = lista_para_clamscan(rutas_ascii);
  const std::vector<std::uint8_t> bytes(contenido.begin(), contenido.end());
  if (!escribir_archivo_completo(lista_ruta, gsl::span<const std::uint8_t>(bytes.data(), bytes.size()))) {
    problema = Problema::fallo;
    return std::nullopt;
  }
  const std::uint64_t mib = (bytes_total + 1024ull * 1024ull - 1ull) / (1024ull * 1024ull);
  const std::chrono::milliseconds limite =
      opciones_.tiempo_de_carga + opciones_.tiempo_por_mib * static_cast<long long>(mib);
  PedidoDeCaja pedido;
  pedido.programa = opciones_.clamav.carpeta + L"\\clamscan.exe";
  pedido.argumentos =
      argumentos_de_clamscan(opciones_.carpeta_base, temporal, lista_ruta, limite, opciones_.solo_base_oficial);
  pedido.carpeta_de_trabajo = opciones_.carpeta_trabajo;
  pedido.carpeta_escribible = temporal;
  pedido.techo_de_memoria = opciones_.techo_de_memoria;
  pedido.tiempo_maximo = limite;
  pedido.prioridad_baja = true;
  DWORD ultima = GetTickCount();
  const std::uint64_t piso =
      entorno_.espacio_libre ? std::min<std::uint64_t>(kReservaDeDisco, entorno_.espacio_libre(temporal) / 2) : 0ull;
  pedido.seguir = [this, &temporal, piso, &ultima]() -> bool {
    if (opciones_.cortar && opciones_.cortar()) {
      return false;
    }
    if (!entorno_.espacio_libre) {
      return true;
    }
    const DWORD ahora = GetTickCount();
    if (static_cast<DWORD>(ahora - ultima) < kCadaCuantoMirarElDisco) {
      return true;
    }
    ultima = ahora;
    return entorno_.espacio_libre(temporal) >= piso;
  };
  const ResultadoDeCaja r = correr_en_caja(pedido);
  DeleteFileW(lista_ruta.c_str());
  borrar_temporales_de(lista_ruta);
  vaciar_arbol(temporal);
  if (r.fin == FinDeCaja::sin_caja) {
    problema = Problema::sin_caja;
    return std::nullopt;
  }
  if (r.fin != FinDeCaja::termino || r.codigo > 2u) {
    return std::nullopt;
  }
  auto salida = leer_salida_de_clamscan(r.salida, rutas_ascii);
  if (!salida) {
    return std::nullopt;
  }
  const std::string motor_ok =
      opciones_.motor_esperado.empty() ? std::string(version_de_clamav()) : opciones_.motor_esperado;
  if (salida->resumen.motor != motor_ok || salida->resumen.firmas < opciones_.minimo_firmas) {
    return std::nullopt;
  }
  return salida;
}

Problema ClamavReal::analizar(const std::vector<ArchivoAAnalizar>& tanda, std::vector<Resultado>& resultados) {
  resultados.assign(tanda.size(), Resultado{});
  const auto cortado = [this]() -> bool { return opciones_.cortar && opciones_.cortar(); };
  if (tanda.empty()) {
    return Problema::ninguno;
  }
  if (!se_puede_armar_la_caja()) {
    return Problema::sin_caja;
  }
  CandadoDeLaBase candado(kEsperaDelCandado, opciones_.cortar);
  if (!candado.tomado()) {
    return Problema::fallo;
  }
  Trabados trab;
  const Problema pp = trabar_programas(opciones_.clamav, trab);
  if (pp != Problema::ninguno) {
    return pp;
  }
  const std::uint64_t ahora = entorno_.ahora_ms ? entorno_.ahora_ms() : 0ull;
  std::uint64_t fecha = 0;
  const Problema pb = trabar_base(opciones_.carpeta_base, ahora, trab, fecha);
  fecha_base_ms_ = fecha;
  if (pb != Problema::ninguno) {
    return pb;
  }
  const auto hay_memoria = [this]() -> bool {
    return !entorno_.memoria_libre || entorno_.memoria_libre() >= kMemoriaLibreParaAnalizar;
  };
  if (!esperar_recurso(hay_memoria, opciones_.espera_por_memoria, opciones_.cortar)) {
    return cortado() ? Problema::fallo : Problema::sin_memoria;
  }
  const auto nucleos_ok = [this]() -> bool {
    const unsigned n = entorno_.nucleos ? entorno_.nucleos() : 2u;
    if (n > 1u) {
      return true;
    }
    return !entorno_.alguien_en_la_voz || !entorno_.alguien_en_la_voz();
  };
  if (!esperar_recurso(nucleos_ok, opciones_.espera_por_voz, opciones_.cortar)) {
    return cortado() ? Problema::fallo : Problema::un_nucleo_en_voz;
  }
  std::vector<std::wstring> ascii(tanda.size());
  std::vector<char> escaneable(tanda.size(), 0);
  std::uint64_t bytes_total = 0;
  for (std::size_t i = 0; i < tanda.size(); ++i) {
    const std::wstring a = ruta_en_ascii(tanda[i].ruta);
    if (a.empty()) {
      continue;
    }
    ascii[i] = a;
    escaneable[i] = 1;
    bytes_total += tanda[i].tamano;
  }
  std::vector<std::wstring> rutas;
  std::vector<std::size_t> indices;
  for (std::size_t i = 0; i < escaneable.size(); ++i) {
    if (escaneable[i] != 0) {
      rutas.push_back(ascii[i]);
      indices.push_back(i);
    }
  }
  if (rutas.empty()) {
    return Problema::ninguno;
  }
  Problema prob_caja = Problema::ninguno;
  const auto salida = correr_clamscan(rutas, bytes_total, prob_caja);
  if (prob_caja == Problema::sin_caja) {
    return Problema::sin_caja;
  }
  if (cortado()) {
    return Problema::fallo;
  }
  if (salida && salida->resultados.size() == rutas.size()) {
    for (std::size_t k = 0; k < rutas.size(); ++k) {
      resultados[indices[k]] = salida->resultados[k];
    }
    return Problema::ninguno;
  }
  for (std::size_t k = 0; k < rutas.size(); ++k) {
    if (cortado()) {
      return Problema::fallo;
    }
    const std::vector<std::wstring> uno{rutas[k]};
    Problema pc = Problema::ninguno;
    const auto una = correr_clamscan(uno, 0ull, pc);
    if (pc == Problema::sin_caja) {
      return Problema::sin_caja;
    }
    if (una && una->resultados.size() == 1) {
      resultados[indices[k]] = una->resultados[0];
    }
  }
  return Problema::ninguno;
}

protocolo::EstadoAntivirus ClamavReal::estado() {
  if (!se_puede_armar_la_caja()) {
    return protocolo::EstadoAntivirus::sin_caja;
  }
  const Problema p = comprobar_programas(opciones_.clamav);
  if (p != Problema::ninguno) {
    return estado_de_problema_programas(p);
  }
  Trabados trab;
  std::uint64_t fecha = 0;
  const std::uint64_t ahora = entorno_.ahora_ms ? entorno_.ahora_ms() : 0ull;
  const Problema pb = trabar_base(opciones_.carpeta_base, ahora, trab, fecha);
  fecha_base_ms_ = fecha;
  if (pb == Problema::sin_base) {
    return ventrik::es_windows_xp() ? protocolo::EstadoAntivirus::sin_base_en_xp
                                    : protocolo::EstadoAntivirus::sin_base;
  }
  if (pb == Problema::base_vencida) {
    return protocolo::EstadoAntivirus::base_vencida;
  }
  if (pb != Problema::ninguno) {
    return protocolo::EstadoAntivirus::sin_base;
  }
  if (entorno_.memoria_total && entorno_.memoria_total() < kMemoriaLibreParaAnalizar) {
    return protocolo::EstadoAntivirus::sin_memoria;
  }
  if (ahora > fecha && (ahora - fecha) >= static_cast<std::uint64_t>(kDiasBaseVieja) * 86400000ull) {
    return protocolo::EstadoAntivirus::base_vieja;
  }
  return protocolo::EstadoAntivirus::listo;
}

std::uint64_t ClamavReal::fecha_de_la_base_ms() {
  if (fecha_base_ms_ == 0) {
    Trabados trab;
    std::uint64_t fecha = 0;
    trabar_base(opciones_.carpeta_base, entorno_.ahora_ms ? entorno_.ahora_ms() : 0ull, trab, fecha);
    fecha_base_ms_ = fecha;
  }
  return fecha_base_ms_;
}

}

Opciones con_lo_de_fabrica(Opciones opciones) {
  opciones.solo_base_oficial = true;
  opciones.minimo_firmas = std::max(opciones.minimo_firmas, kMinimoDeFirmas);
  opciones.motor_esperado.clear();
  return opciones;
}

std::unique_ptr<Antivirus> clamav(Opciones opciones, Entorno entorno) {
  if (!es_el_programa_de_pruebas()) {
    opciones = con_lo_de_fabrica(std::move(opciones));
  }
  return std::make_unique<ClamavReal>(std::move(opciones), std::move(entorno));
}

Actualizacion actualizar_base(const Opciones& opciones, InformeDeActualizacion* informe) {
  if (!se_puede_armar_la_caja()) {
    return Actualizacion::sin_caja;
  }
  CandadoDeLaBase candado(kEsperaDelCandado, opciones.cortar);
  if (!candado.tomado()) {
    return Actualizacion::fallo;
  }
  const std::wstring prep = opciones.carpeta_trabajo + L"\\fresh";
  const std::wstring datos = prep + L"\\datos";
  const DWORD atributos_datos = GetFileAttributesW(datos.c_str());
  if (atributos_datos != INVALID_FILE_ATTRIBUTES && (atributos_datos & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
    RemoveDirectoryW(datos.c_str());
  }
  if (!crear_carpetas(datos)) {
    return Actualizacion::fallo;
  }
  const std::wstring conf = prep + L"\\freshclam.conf";
  const std::string texto_conf = "DatabaseDirectory " + a_utf8_simple(datos) +
                                 "\nDatabaseMirror database.clamav.net\nScriptedUpdates no\nTestDatabases no\n";
  const std::vector<std::uint8_t> conf_bytes(texto_conf.begin(), texto_conf.end());
  if (!escribir_archivo_completo(conf, gsl::span<const std::uint8_t>(conf_bytes.data(), conf_bytes.size()))) {
    return Actualizacion::fallo;
  }
  PedidoDeCaja pedido;
  pedido.programa = opciones.clamav.carpeta + L"\\freshclam.exe";
  const std::wstring anotado = datos + L"\\freshclam.log";
  DeleteFileW(anotado.c_str());
  pedido.argumentos = {L"--config-file=" + conf, L"--datadir=" + datos, L"--stdout", L"--quiet", L"--log=" + anotado};
  pedido.carpeta_de_trabajo = prep;
  pedido.carpeta_escribible = datos;
  pedido.techo_de_memoria = opciones.techo_de_memoria;
  pedido.tiempo_maximo = std::chrono::milliseconds(600000);
  pedido.prioridad_baja = true;
  pedido.con_internet = true;
  pedido.seguir = [&opciones]() -> bool { return !opciones.cortar || !opciones.cortar(); };
  const ResultadoDeCaja r = correr_en_caja(pedido);
  if (r.fin == FinDeCaja::sin_caja) {
    return Actualizacion::sin_caja;
  }
  std::vector<std::uint8_t> registro;
  if (!leer_archivo_entero(anotado, registro, 1u << 20)) {
    registro.clear();
  }
  const std::string todo = std::string(registro.begin(), registro.end()) + r.salida + r.errores;
  const auto fc = leer_salida_de_freshclam(todo);
  if (informe != nullptr) {
    *informe = InformeDeActualizacion{fc.has_value() && fc->vieja, fc ? fc->primer_error : std::string(), {}, todo};
  }
  if (fc && fc->enfriamiento) {
    return Actualizacion::fallo;
  }
  if (r.fin != FinDeCaja::termino) {
    return Actualizacion::fallo;
  }
  bool alguno_movido = false;
  bool alguno_valido = false;
  const std::uint64_t ahora_ms = opciones.ahora_ms ? opciones.ahora_ms() : ahora_en_ms_del_sistema();
  const protocolo::BaseDeVirus bases[] = {protocolo::BaseDeVirus::principal, protocolo::BaseDeVirus::diaria,
                                          protocolo::BaseDeVirus::bytecode};
  for (const protocolo::BaseDeVirus b : bases) {
    const wchar_t* nombre = nombre_de_base(b);
    const std::wstring origen = datos + L"\\" + nombre;
    const auto cab = leer_cabecera_de_archivo(origen);
    if (!cab) {
      continue;
    }
    alguno_valido = true;
    std::vector<std::uint8_t> contenido;
    if (!leer_archivo_entero(origen, contenido)) {
      continue;
    }
    if (instalar_base(opciones.carpeta_base, b, gsl::span<const std::uint8_t>(contenido.data(), contenido.size()),
                      ahora_ms, opciones.cortar)) {
      alguno_movido = true;
    }
  }
  DeleteFileW(conf.c_str());
  if (r.codigo != 0) {
    return Actualizacion::fallo;
  }
  if (!alguno_valido) {
    return Actualizacion::base_mala;
  }
  for (const protocolo::BaseDeVirus b : bases) {
    const auto puesta =
        informe != nullptr ? leer_cabecera_de_archivo(opciones.carpeta_base + L"\\" + nombre_de_base(b)) : std::nullopt;
    if (puesta) {
      informe->versiones += (informe->versiones.empty() ? "" : ", ") + a_utf8_simple(nombre_de_base(b)) + " " +
                            std::to_string(puesta->version);
    }
  }
  return alguno_movido ? Actualizacion::actualizada : Actualizacion::al_dia;
}

}
