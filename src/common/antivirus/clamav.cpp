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

bool esperar_recurso(const std::function<bool()>& libre, std::chrono::minutes espera) {
  if (libre()) {
    return true;
  }
  const DWORD inicio = GetTickCount();
  const std::uint64_t tope_ms = static_cast<std::uint64_t>(espera.count()) * 60000ull;
  for (;;) {
    if (static_cast<std::uint64_t>(GetTickCount() - inicio) >= tope_ms) {
      return libre();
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

bool leer_archivo_entero(const std::wstring& ruta, std::vector<std::uint8_t>& fuera) {
  GuardiaDeArchivo g(
      CreateFileW(ruta.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
  if (g.h == INVALID_HANDLE_VALUE) {
    return false;
  }
  LARGE_INTEGER t{};
  if (GetFileSizeEx(g.h, &t) == 0 || t.QuadPart < 0 || static_cast<std::uint64_t>(t.QuadPart) > kMaximoBytesBase) {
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

void borrar_lo_de_adentro(const std::wstring& carpeta, int profundidad) {
  if (profundidad > 16) {
    return;
  }
  WIN32_FIND_DATAW dato{};
  const HANDLE buscador = FindFirstFileW((carpeta + L"\\*").c_str(), &dato);
  if (buscador == INVALID_HANDLE_VALUE) {
    return;
  }
  do {
    if (es_punto_o_puntos(dato)) {
      continue;
    }
    const std::wstring ruta = carpeta + L"\\" + dato.cFileName;
    const bool es_carpeta = (dato.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    if (es_carpeta && (dato.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
      RemoveDirectoryW(ruta.c_str());
    } else if (es_carpeta) {
      borrar_lo_de_adentro(ruta, profundidad + 1);
      RemoveDirectoryW(ruta.c_str());
    } else {
      SetFileAttributesW(ruta.c_str(), FILE_ATTRIBUTE_NORMAL);
      DeleteFileW(ruta.c_str());
    }
  } while (FindNextFileW(buscador, &dato) != 0);
  FindClose(buscador);
}

bool vaciar_carpeta(const std::wstring& carpeta) {
  if (carpeta.empty() || !crear_carpetas(carpeta)) {
    return false;
  }
  const DWORD atributos = GetFileAttributesW(carpeta.c_str());
  if (atributos == INVALID_FILE_ATTRIBUTES || (atributos & FILE_ATTRIBUTE_DIRECTORY) == 0 ||
      (atributos & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
    return false;
  }
  borrar_lo_de_adentro(carpeta, 0);
  WIN32_FIND_DATAW dato{};
  const HANDLE buscador = FindFirstFileW((carpeta + L"\\*").c_str(), &dato);
  if (buscador == INVALID_HANDLE_VALUE) {
    return false;
  }
  bool vacia = true;
  do {
    vacia = es_punto_o_puntos(dato);
  } while (vacia && FindNextFileW(buscador, &dato) != 0);
  FindClose(buscador);
  return vacia;
}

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
  if (!vaciar_carpeta(temporal)) {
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
  if (entorno_.espacio_libre) {
    const std::uint64_t piso = std::min<std::uint64_t>(kReservaDeDisco, entorno_.espacio_libre(temporal) / 2);
    pedido.seguir = [this, &temporal, piso, &ultima]() -> bool {
      const DWORD ahora = GetTickCount();
      if (static_cast<DWORD>(ahora - ultima) < kCadaCuantoMirarElDisco) {
        return true;
      }
      ultima = ahora;
      return entorno_.espacio_libre(temporal) >= piso;
    };
  }
  const ResultadoDeCaja r = correr_en_caja(pedido);
  DeleteFileW(lista_ruta.c_str());
  borrar_temporales_de(lista_ruta);
  vaciar_carpeta(temporal);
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
  if (tanda.empty()) {
    return Problema::ninguno;
  }
  if (!se_puede_armar_la_caja()) {
    return Problema::sin_caja;
  }
  CandadoDeLaBase candado(kEsperaDelCandado);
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
  if (!esperar_recurso(hay_memoria, opciones_.espera_por_memoria)) {
    return Problema::sin_memoria;
  }
  const auto nucleos_ok = [this]() -> bool {
    const unsigned n = entorno_.nucleos ? entorno_.nucleos() : 2u;
    if (n > 1u) {
      return true;
    }
    return !entorno_.alguien_en_la_voz || !entorno_.alguien_en_la_voz();
  };
  if (!esperar_recurso(nucleos_ok, opciones_.espera_por_voz)) {
    return Problema::un_nucleo_en_voz;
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
  if (salida && salida->resultados.size() == rutas.size()) {
    for (std::size_t k = 0; k < rutas.size(); ++k) {
      resultados[indices[k]] = salida->resultados[k];
    }
    return Problema::ninguno;
  }
  for (std::size_t k = 0; k < rutas.size(); ++k) {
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

Actualizacion actualizar_base(const Opciones& opciones, bool* vieja) {
  if (!se_puede_armar_la_caja()) {
    return Actualizacion::sin_caja;
  }
  CandadoDeLaBase candado(kEsperaDelCandado);
  if (!candado.tomado()) {
    return Actualizacion::fallo;
  }
  const std::wstring prep = opciones.carpeta_trabajo + L"\\fresh";
  const std::wstring datos = prep + L"\\datos";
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
  pedido.argumentos = {L"--config-file=" + conf, L"--datadir=" + datos, L"--stdout"};
  pedido.carpeta_de_trabajo = prep;
  pedido.carpeta_escribible = datos;
  pedido.techo_de_memoria = opciones.techo_de_memoria;
  pedido.tiempo_maximo = std::chrono::milliseconds(600000);
  pedido.prioridad_baja = true;
  const ResultadoDeCaja r = correr_en_caja(pedido);
  if (r.fin == FinDeCaja::sin_caja) {
    return Actualizacion::sin_caja;
  }
  const std::string todo = r.salida + r.errores;
  const auto fc = leer_salida_de_freshclam(todo);
  if (vieja != nullptr) {
    *vieja = fc.has_value() && fc->vieja;
  }
  if (fc && fc->enfriamiento) {
    return Actualizacion::fallo;
  }
  if (r.fin != FinDeCaja::termino) {
    return Actualizacion::fallo;
  }
  bool alguno_movido = false;
  bool alguno_valido = false;
  const std::uint64_t ahora_ms = ahora_en_ms_del_sistema();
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
                      ahora_ms)) {
      alguno_movido = true;
    }
  }
  DeleteFileW(conf.c_str());
  if (!alguno_valido) {
    return Actualizacion::base_mala;
  }
  return alguno_movido ? Actualizacion::actualizada : Actualizacion::al_dia;
}

}
