#include "server/archivos.h"

#include <algorithm>
#include <chrono>
#include <string>
#include <utility>

#include <windows.h>

#include "common/archivos.h"

namespace ventrik::servidor {
namespace {
std::int64_t micros(Instante instante) {
  return std::chrono::duration_cast<std::chrono::microseconds>(instante.time_since_epoch()).count();
}

template <typename Duracion>
std::uint64_t ms_de(Duracion duracion) {
  return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(duracion).count());
}

bool existe(const std::wstring& ruta) { return GetFileAttributesW(ruta.c_str()) != INVALID_FILE_ATTRIBUTES; }

void borrar_si_puedo(const std::wstring& ruta) {
  unsigned long error = 0;
  disco::borrar(ruta, error);
}

bool mover_a(HANDLE manija, std::uint64_t lugar) {
  LARGE_INTEGER donde = {};
  donde.QuadPart = static_cast<LONGLONG>(lugar);
  return SetFilePointerEx(manija, donde, nullptr, FILE_BEGIN) != 0;
}

disco::Archivo abrir_con(const std::wstring& ruta, DWORD acceso, DWORD compartir, DWORD como, unsigned long& error,
                         disco::Archivo (*armar)(void*)) {
  const HANDLE manija = CreateFileW(ruta.c_str(), acceso, compartir, nullptr, como, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (manija == INVALID_HANDLE_VALUE) {
    error = GetLastError();
    return disco::Archivo();
  }
  error = 0;
  return armar(manija);
}
}

namespace disco {
bool es_del_antivirus_de_windows(unsigned long error) {
  return error == kBloqueadoPorWindows || error == kBorradoPorWindows;
}

bool no_existe(unsigned long error) { return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND; }

bool lo_comio_windows(const std::wstring& ruta, unsigned long error) {
  if (es_del_antivirus_de_windows(error)) {
    return true;
  }
  if (error != ERROR_FILE_NOT_FOUND) {
    return false;
  }
  const std::wstring::size_type posicion = ruta.find_last_of(L'\\');
  if (posicion == std::wstring::npos || posicion == 0) {
    return false;
  }
  const DWORD atributos = GetFileAttributesW(ruta.substr(0, posicion).c_str());
  return atributos != INVALID_FILE_ATTRIBUTES && (atributos & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

Archivo::~Archivo() { cerrar(); }

Archivo::Archivo(Archivo&& otro) noexcept : manija_(std::exchange(otro.manija_, nullptr)) {}

Archivo& Archivo::operator=(Archivo&& otro) noexcept {
  if (this != &otro) {
    cerrar();
    manija_ = std::exchange(otro.manija_, nullptr);
  }
  return *this;
}

Archivo Archivo::abrir_para_leer(const std::wstring& ruta, unsigned long& error) {
  return abrir_con(ruta, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, OPEN_EXISTING, error,
                   [](void* manija) { return Archivo(manija); });
}

Archivo Archivo::crear(const std::wstring& ruta, unsigned long& error) {
  return abrir_con(ruta, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, CREATE_NEW, error,
                   [](void* manija) { return Archivo(manija); });
}

Archivo Archivo::abrir_para_seguir(const std::wstring& ruta, unsigned long& error) {
  return abrir_con(ruta, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, OPEN_EXISTING, error,
                   [](void* manija) { return Archivo(manija); });
}

bool Archivo::valido() const { return manija_ != nullptr && manija_ != INVALID_HANDLE_VALUE; }

bool Archivo::leer_en(std::uint64_t lugar, gsl::span<std::uint8_t> destino, unsigned long& error) {
  if (!valido() || !mover_a(manija_, lugar)) {
    error = GetLastError();
    return false;
  }
  while (!destino.empty()) {
    DWORD leidos = 0;
    const auto pedir = static_cast<DWORD>(std::min<std::size_t>(destino.size(), 1 << 20));
    if (ReadFile(manija_, destino.data(), pedir, &leidos, nullptr) == 0) {
      error = GetLastError();
      return false;
    }
    if (leidos == 0) {
      error = ERROR_HANDLE_EOF;
      return false;
    }
    destino = destino.subspan(leidos);
  }
  return true;
}

bool Archivo::escribir_en(std::uint64_t lugar, gsl::span<const std::uint8_t> datos, unsigned long& error) {
  if (!valido() || !mover_a(manija_, lugar)) {
    error = GetLastError();
    return false;
  }
  while (!datos.empty()) {
    DWORD escritos = 0;
    const auto pedir = static_cast<DWORD>(std::min<std::size_t>(datos.size(), 1 << 20));
    if (WriteFile(manija_, datos.data(), pedir, &escritos, nullptr) == 0) {
      error = GetLastError();
      return false;
    }
    if (escritos == 0) {
      error = ERROR_WRITE_FAULT;
      return false;
    }
    datos = datos.subspan(escritos);
  }
  return true;
}

std::optional<std::uint64_t> Archivo::largo() const {
  LARGE_INTEGER tamano = {};
  if (!valido() || GetFileSizeEx(manija_, &tamano) == 0 || tamano.QuadPart < 0) {
    return std::nullopt;
  }
  return static_cast<std::uint64_t>(tamano.QuadPart);
}

bool Archivo::cortar_en(std::uint64_t largo) { return valido() && mover_a(manija_, largo) && SetEndOfFile(manija_) != 0; }

bool Archivo::asentar() { return valido() && FlushFileBuffers(manija_) != 0; }

void Archivo::cerrar() {
  if (valido()) {
    CloseHandle(manija_);
  }
  manija_ = nullptr;
}

bool borrar(const std::wstring& ruta, unsigned long& error) {
  if (DeleteFileW(ruta.c_str()) == 0) {
    error = GetLastError();
    return false;
  }
  return true;
}

std::optional<CabeceraAlmacen> leer_cabecera_de(Archivo& archivo, unsigned long& error) {
  std::array<std::uint8_t, kBytesCabeceraAlmacen> bytes{};
  if (!archivo.leer_en(0, bytes, error)) {
    return std::nullopt;
  }
  return leer_cabecera(bytes);
}

std::optional<cifrado::Secreto> leer_pedazo(Archivo& archivo, const CabeceraAlmacen& cabecera,
                                            const cifrado::Secreto* clave, std::uint64_t numero, unsigned long& error) {
  const std::uint64_t largo = largo_del_pedazo(cabecera.tamano, numero);
  if (largo == 0) {
    error = ERROR_INVALID_DATA;
    return std::nullopt;
  }
  if (!cabecera.cifrado) {
    cifrado::Secreto claro(static_cast<std::size_t>(largo));
    if (!archivo.leer_en(lugar_del_pedazo(false, numero), claro.bytes(), error)) {
      return std::nullopt;
    }
    return claro;
  }
  std::vector<std::uint8_t> sellado(static_cast<std::size_t>(largo + kBytesExtraPedazoCifrado));
  if (clave == nullptr) {
    error = ERROR_INVALID_DATA;
    return std::nullopt;
  }
  if (!archivo.leer_en(lugar_del_pedazo(true, numero), sellado, error)) {
    return std::nullopt;
  }
  auto abierto = abrir_pedazo(*clave, cabecera.id, numero, cabecera.tamano, sellado);
  if (!abierto) {
    error = ERROR_INVALID_DATA;
  }
  return abierto;
}

bool escribir_pedazo(Archivo& archivo, const CabeceraAlmacen& cabecera, const cifrado::Secreto* clave,
                     std::uint64_t numero, gsl::span<const std::uint8_t> claro, unsigned long& error) {
  if (!cabecera.cifrado) {
    return archivo.escribir_en(lugar_del_pedazo(false, numero), claro, error);
  }
  const auto sellado = clave != nullptr ? sellar_pedazo(*clave, cabecera.id, numero, cabecera.tamano, claro)
                                        : std::nullopt;
  if (!sellado) {
    error = ERROR_INVALID_DATA;
    return false;
  }
  return archivo.escribir_en(lugar_del_pedazo(true, numero), *sellado, error);
}

bool medir_disco(const std::wstring& carpeta, std::uint64_t& libre, std::uint64_t& total) {
  ULARGE_INTEGER disponible = {};
  ULARGE_INTEGER todo = {};
  if (GetDiskFreeSpaceExW(carpeta.c_str(), &disponible, &todo, nullptr) == 0) {
    return false;
  }
  libre = disponible.QuadPart;
  total = todo.QuadPart;
  return true;
}

std::vector<std::wstring> nombres_en(const std::wstring& carpeta) {
  std::vector<std::wstring> nombres;
  WIN32_FIND_DATAW encontrado = {};
  const HANDLE busqueda = FindFirstFileW((carpeta + L"\\*").c_str(), &encontrado);
  if (busqueda == INVALID_HANDLE_VALUE) {
    return nombres;
  }
  do {
    if ((encontrado.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
      nombres.emplace_back(encontrado.cFileName);
    }
  } while (nombres.size() < 100000 && FindNextFileW(busqueda, &encontrado) != 0);
  FindClose(busqueda);
  return nombres;
}
}

Huella::Huella() {
  mbedtls_sha256_init(&contexto_);
  mbedtls_sha256_starts(&contexto_, 0);
}

Huella::~Huella() { mbedtls_sha256_free(&contexto_); }

void Huella::reiniciar() {
  mbedtls_sha256_free(&contexto_);
  mbedtls_sha256_init(&contexto_);
  mbedtls_sha256_starts(&contexto_, 0);
}

void Huella::sumar(gsl::span<const std::uint8_t> datos) {
  if (!datos.empty()) {
    mbedtls_sha256_update(&contexto_, datos.data(), datos.size());
  }
}

protocolo::HuellaArchivo Huella::terminar() {
  protocolo::HuellaArchivo resultado{};
  mbedtls_sha256_finish(&contexto_, resultado.data());
  reiniciar();
  return resultado;
}

std::string detalle_de_bloqueo(std::size_t cuenta, std::string_view firma) {
  std::string limpia;
  for (const char letra : firma) {
    if (letra >= 0x21 && letra <= 0x7E) {
      limpia.push_back(letra);
    }
  }
  if (limpia.empty()) {
    limpia = "?";
  }
  std::string texto = cuenta > 1 ? std::to_string(cuenta) + "x " + limpia : limpia;
  if (texto.size() > 32) {
    texto.resize(32);
  }
  return texto;
}

Puesto::Puesto(OpcionesArchivos opciones, EntornoDeArchivos entorno)
    : opciones_(std::move(opciones)), entorno_(std::move(entorno)) {}

Puesto::~Puesto() = default;

bool Puesto::arrancar(std::vector<ArchivoGuardado> guardados, std::optional<cifrado::Boveda> maestra,
                      ReglasDeArchivos reglas, std::vector<Canal> canales, std::uint64_t ahora_ms) {
  maestra_ = std::move(maestra);
  reglas_ = reglas;
  canales_ = std::move(canales);
  if (opciones_.carpeta.empty() || !crear_carpetas(opciones_.carpeta) ||
      !crear_carpetas(opciones_.carpeta + kSubcarpetaAnalisis)) {
    return false;
  }
  const std::wstring marca = opciones_.carpeta + kArchivoMarcaCarpeta;
  if (!existe(marca) && disco::nombres_en(opciones_.carpeta).empty()) {
    const std::string contenido = "ventrik archivos v1";
    escribir_archivo_nuevo(marca, gsl::make_span(reinterpret_cast<const std::uint8_t*>(contenido.data()),
                                                 contenido.size()));
  }
  for (const ArchivoGuardado& fila : guardados) {
    Guardado archivo;
    archivo.id = fila.id;
    archivo.canal = fila.canal;
    archivo.autor = fila.autor;
    archivo.tamano = fila.tamano;
    archivo.estado = fila.estado;
    archivo.cifrado = fila.cifrado;
    archivo.generacion = fila.generacion;
    archivo.retomar = fila.retomar;
    archivo.creado_ms = fila.creado_ms;
    archivo.cambiado_ms = fila.cambiado_ms;
    const auto clave = fila.cifrado ? clave_de(fila.id) : std::nullopt;
    auto datos = fila.cifrado ? (clave ? abrir_datos(*clave, fila.id, fila.datos) : std::nullopt) : leer_datos(fila.datos);
    if (datos) {
      archivo.datos = std::move(*datos);
    } else if (archivo.estado != protocolo::EstadoArchivo::por_borrar) {
      archivo.estado = protocolo::EstadoArchivo::por_borrar;
      cambiar_estado_en_base(fila.id, archivo.estado);
    }
    archivos_[fila.id] = std::move(archivo);
  }
  limpiar_al_arrancar(ahora_ms);
  for (auto& [id, archivo] : archivos_) {
    if (archivo.estado == protocolo::EstadoArchivo::analizando) {
      decidir(archivo);
    }
  }
  if (reglas_.cifrar) {
    encolar_para_cifrar();
  }
  segundo_desde_ = std::chrono::steady_clock::now();
  actualizar_ritmo(segundo_desde_);
  listo_ = true;
  return true;
}

void Puesto::limpiar_al_arrancar(std::uint64_t ahora_ms) {
  using protocolo::EstadoArchivo;
  for (auto& [id, archivo] : archivos_) {
    const bool vencida = archivo.estado == EstadoArchivo::subiendo && archivo.cambiado_ms <= ahora_ms &&
                         ahora_ms - archivo.cambiado_ms >= ms_de(opciones_.a_medias_vencen);
    if (vencida || archivo.estado == EstadoArchivo::bloqueado || archivo.estado == EstadoArchivo::bloqueado_por_windows ||
        archivo.estado == EstadoArchivo::no_se_pudo_analizar) {
      por_borrar(archivo);
    } else if (archivo.estado == EstadoArchivo::por_borrar &&
               std::find(borrar_.begin(), borrar_.end(), id) == borrar_.end()) {
      borrar_.push_back(id);
    }
  }
  if (existe(opciones_.carpeta + kArchivoMarcaCarpeta)) {
    for (const std::wstring& nombre : disco::nombres_en(opciones_.carpeta)) {
      const auto id = id_de_nombre(nombre);
      const auto encontrado = id ? archivos_.find(*id) : archivos_.end();
      if ((id && (encontrado == archivos_.end() || encontrado->second.estado == EstadoArchivo::ya_no_esta)) ||
          id_con(nombre, kExtensionTemporal)) {
        borrar_si_puedo(opciones_.carpeta + L"\\" + nombre);
      }
    }
  }
  const std::wstring analisis = opciones_.carpeta + kSubcarpetaAnalisis;
  for (const std::wstring& nombre : disco::nombres_en(analisis)) {
    if (id_con(nombre, kExtensionAnalisis)) {
      borrar_si_puedo(analisis + L"\\" + nombre);
    }
  }
  borrar_pendientes(ahora_ms);
}

std::wstring Puesto::ruta_de(const protocolo::IdArchivo& id) const {
  return opciones_.carpeta + L"\\" + nombre_en_disco(id);
}

std::optional<cifrado::Secreto> Puesto::clave_de(const protocolo::IdArchivo& id) const {
  return maestra_ ? clave_de_archivo(*maestra_, id) : std::nullopt;
}

std::optional<std::vector<std::uint8_t>> Puesto::datos_para_la_base(const Guardado& archivo) const {
  if (!archivo.cifrado) {
    return armar_datos(archivo.datos);
  }
  const auto clave = clave_de(archivo.id);
  return clave ? sellar_datos(*clave, archivo.id, archivo.datos) : std::nullopt;
}

bool Puesto::guardar_en_base(const Guardado& archivo) {
  auto datos = datos_para_la_base(archivo);
  if (!datos) {
    return false;
  }
  ArchivoGuardado fila;
  fila.id = archivo.id;
  fila.canal = archivo.canal;
  fila.autor = archivo.autor;
  fila.tamano = archivo.tamano;
  fila.estado = archivo.estado;
  fila.datos = std::move(*datos);
  fila.cifrado = archivo.cifrado;
  fila.generacion = archivo.generacion;
  fila.retomar = archivo.retomar;
  fila.creado_ms = archivo.creado_ms;
  fila.cambiado_ms = archivo.cambiado_ms;
  return entorno_.pedir_a_la_base([fila](Base& base) -> std::function<void()> {
    base.guardar_archivo(fila);
    return {};
  });
}

void Puesto::cambiar_estado_en_base(const protocolo::IdArchivo& id, protocolo::EstadoArchivo estado) {
  const std::uint64_t ahora = entorno_.ahora_ms();
  entorno_.pedir_a_la_base([id, estado, ahora](Base& base) -> std::function<void()> {
    base.cambiar_estado_de_archivo(id, estado, ahora);
    return {};
  });
}

void Puesto::por_borrar(Guardado& archivo) {
  const bool en_lista = std::find(borrar_.begin(), borrar_.end(), archivo.id) != borrar_.end();
  if (archivo.estado == protocolo::EstadoArchivo::por_borrar && en_lista) {
    return;
  }
  archivo.estado = protocolo::EstadoArchivo::por_borrar;
  archivo.en_cuarentena = false;
  archivo.publicando = false;
  archivo.proximo_borrado_ms = 0;
  cuarentena_.erase(std::remove(cuarentena_.begin(), cuarentena_.end(), archivo.id), cuarentena_.end());
  cambiar_estado_en_base(archivo.id, archivo.estado);
  if (!en_lista) {
    borrar_.push_back(archivo.id);
  }
}

void Puesto::borrar_pendientes(std::uint64_t ahora_ms) {
  for (std::size_t i = 0; i < borrar_.size();) {
    const protocolo::IdArchivo id = borrar_[i];
    const auto encontrado = archivos_.find(id);
    if (encontrado == archivos_.end()) {
      borrar_.erase(borrar_.begin() + static_cast<std::ptrdiff_t>(i));
      continue;
    }
    Guardado& archivo = encontrado->second;
    if (archivo.abiertos > 0 || ahora_ms < archivo.proximo_borrado_ms) {
      ++i;
      continue;
    }
    unsigned long error = 0;
    const bool borrado = disco::borrar(ruta_de(id), error) || disco::no_existe(error);
    borrar_si_puedo(opciones_.carpeta + kSubcarpetaAnalisis + L"\\" + nombre_con(id, kExtensionAnalisis));
    if (!borrado) {
      archivo.proximo_borrado_ms = ahora_ms + ms_de(opciones_.reintentar_borrado);
      ++i;
      continue;
    }
    entorno_.pedir_a_la_base([id](Base& base) -> std::function<void()> {
      base.borrar_fila_de_archivo(id);
      return {};
    });
    archivos_.erase(encontrado);
    borrar_.erase(borrar_.begin() + static_cast<std::ptrdiff_t>(i));
  }
}

void Puesto::marcar_por_borrar(const std::vector<protocolo::IdArchivo>& ids) {
  for (const protocolo::IdArchivo& id : ids) {
    const auto encontrado = archivos_.find(id);
    if (encontrado == archivos_.end() || encontrado->second.estado == protocolo::EstadoArchivo::por_borrar) {
      continue;
    }
    for (auto& [numero_conexion, conexion] : conexiones_) {
      for (std::size_t i = conexion.transferencias.size(); i-- > 0;) {
        if (conexion.transferencias[i].id == id) {
          rechazar(conexion, conexion.transferencias[i].numero, protocolo::MotivoNegado::ya_no_esta);
          soltar(conexion, conexion.transferencias[i], false);
        }
      }
    }
    por_borrar(encontrado->second);
  }
}

bool Puesto::abrir(std::uint32_t conexion, std::uint32_t control, const ClaveDeUsuario& clave, std::uint32_t ip,
                   PermisoDeArchivos permiso, Instante ahora) {
  const auto misma_ip = static_cast<std::size_t>(std::count_if(
      conexiones_.begin(), conexiones_.end(), [ip](const auto& otra) { return otra.second.ip == ip; }));
  if (!listo_ || misma_ip >= opciones_.conexiones_por_ip) {
    return false;
  }
  for (auto& otra : conexiones_) {
    if (otra.second.control == control) {
      otra.second.cerrar = true;
    }
  }
  Conexion& nueva = conexiones_[conexion];
  nueva.control = control;
  nueva.clave = clave;
  nueva.ip = ip;
  nueva.permiso = permiso;
  nueva.ultimo_uso = ahora;
  responder(nueva, protocolo::ConexionDeArchivos{opciones_.pedazos_en_vuelo});
  return true;
}

void Puesto::cerrar(std::uint32_t conexion) {
  const auto encontrada = conexiones_.find(conexion);
  if (encontrada == conexiones_.end()) {
    return;
  }
  Conexion& cerrada = encontrada->second;
  while (!cerrada.transferencias.empty()) {
    soltar(cerrada, cerrada.transferencias.back(), false);
  }
  const std::uint32_t control = cerrada.control;
  conexiones_.erase(encontrada);
  if (std::none_of(conexiones_.begin(), conexiones_.end(),
                   [control](const auto& otra) { return otra.second.control == control; })) {
    entorno_.avisar(ArchivosCerrados{control});
  }
}

bool Puesto::hay_que_cerrar(std::uint32_t conexion) const {
  const auto encontrada = conexiones_.find(conexion);
  return encontrada == conexiones_.end() || encontrada->second.cerrar;
}

std::vector<std::uint8_t>* Puesto::salida(std::uint32_t conexion) {
  const auto encontrada = conexiones_.find(conexion);
  return encontrada == conexiones_.end() ? nullptr : &encontrada->second.salida;
}

std::vector<std::uint32_t> Puesto::conexiones_de_control(std::uint32_t control) const {
  std::vector<std::uint32_t> ids;
  for (const auto& [id, conexion] : conexiones_) {
    if (conexion.control == control) {
      ids.push_back(id);
    }
  }
  return ids;
}

void Puesto::permiso(std::uint32_t control, PermisoDeArchivos permiso) {
  for (auto& otra : conexiones_) {
    if (otra.second.control == control) {
      otra.second.permiso = permiso;
      otra.second.cerrar = otra.second.cerrar || permiso.restringida;
      auto& transferencias = otra.second.transferencias;
      for (std::size_t i = transferencias.size(); i-- > 0;) {
        auto& una = transferencias[i];
        if (una.subida || una.plana) {
          continue;
        }
        const auto encontrado = archivos_.find(una.id);
        const std::optional<protocolo::MotivoNegado> motivo =
            encontrado == archivos_.end() ? std::optional<protocolo::MotivoNegado>(protocolo::MotivoNegado::no_existe)
                                          : servidor::puede_leer(permiso.persona, canales_, encontrado->second.canal);
        if (motivo) {
          const std::uint32_t numero = una.numero;
          soltar(otra.second, una, false);
          rechazar(otra.second, numero, *motivo);
        }
      }
    }
  }
}

void Puesto::canales(std::vector<Canal> canales) {
  canales_ = std::move(canales);
  std::vector<protocolo::IdArchivo> sin_canal;
  for (const auto& [id, archivo] : archivos_) {
    if (buscar_canal(canales_, archivo.canal) == nullptr && archivo.estado != protocolo::EstadoArchivo::por_borrar &&
        archivo.estado != protocolo::EstadoArchivo::ya_no_esta) {
      sin_canal.push_back(id);
    }
  }
  for (auto& [numero_conexion, conexion] : conexiones_) {
    for (std::size_t i = conexion.transferencias.size(); i-- > 0;) {
      if (std::find(sin_canal.begin(), sin_canal.end(), conexion.transferencias[i].id) != sin_canal.end()) {
        rechazar(conexion, conexion.transferencias[i].numero, protocolo::MotivoNegado::no_existe);
        soltar(conexion, conexion.transferencias[i], false);
      }
    }
  }
  for (const protocolo::IdArchivo& id : sin_canal) {
    por_borrar(archivos_.at(id));
  }
}

void Puesto::reglas(ReglasDeArchivos reglas) {
  const bool prender = reglas.cifrar && !reglas_.cifrar;
  reglas_ = reglas;
  if (prender) {
    encolar_para_cifrar();
  }
  actualizar_ritmo(std::chrono::steady_clock::now());
}

void Puesto::encolar_para_cifrar() {
  for (const auto& [id, archivo] : archivos_) {
    if (!archivo.cifrado && protocolo::esta_publicado(archivo.estado) &&
        std::find(por_cifrar_.begin(), por_cifrar_.end(), id) == por_cifrar_.end()) {
      por_cifrar_.push_back(id);
    }
  }
}

void Puesto::soltar_conversion(bool reintentar) {
  if (!convirtiendo_) {
    return;
  }
  const protocolo::IdArchivo id = convirtiendo_->id;
  convirtiendo_.reset();
  borrar_si_puedo(opciones_.carpeta + L"\\" + nombre_con(id, kExtensionTemporal));
  if (reintentar) {
    por_cifrar_.push_back(id);
  }
}

bool Puesto::cifrar_viejos() {
  if (!reglas_.cifrar || !maestra_) {
    soltar_conversion(false);
    por_cifrar_.clear();
    return false;
  }
  while (!convirtiendo_ && !por_cifrar_.empty()) {
    const protocolo::IdArchivo id = por_cifrar_.front();
    por_cifrar_.pop_front();
    const auto encontrado = archivos_.find(id);
    if (encontrado == archivos_.end() || encontrado->second.cifrado ||
        !protocolo::esta_publicado(encontrado->second.estado)) {
      continue;
    }
    if (encontrado->second.abiertos > 0) {
      por_cifrar_.push_back(id);
      return false;
    }
    unsigned long error = 0;
    disco::Archivo origen = disco::Archivo::abrir_para_leer(ruta_de(id), error);
    const auto cabecera = origen.valido() ? disco::leer_cabecera_de(origen, error) : std::nullopt;
    auto clave = clave_de(id);
    const std::wstring temporal = opciones_.carpeta + L"\\" + nombre_con(id, kExtensionTemporal);
    borrar_si_puedo(temporal);
    if (!cabecera || cabecera->cifrado || cabecera->id != id || cabecera->tamano != encontrado->second.tamano || !clave) {
      continue;
    }
    disco::Archivo destino = disco::Archivo::crear(temporal, error);
    if (!destino.valido() || !destino.escribir_en(0, armar_cabecera({true, cabecera->tamano, id}), error)) {
      destino.cerrar();
      borrar_si_puedo(temporal);
      continue;
    }
    convirtiendo_ = Conversion{id, std::move(origen), std::move(destino), cabecera->tamano, 0, std::move(clave)};
  }
  if (!convirtiendo_) {
    return false;
  }
  Conversion& conversion = *convirtiendo_;
  const auto encontrado = archivos_.find(conversion.id);
  if (encontrado == archivos_.end() || !protocolo::esta_publicado(encontrado->second.estado) ||
      encontrado->second.abiertos > 0) {
    soltar_conversion(encontrado != archivos_.end() && encontrado->second.abiertos > 0);
    return false;
  }
  const CabeceraAlmacen en_claro{false, conversion.tamano, conversion.id};
  const CabeceraAlmacen cifrada{true, conversion.tamano, conversion.id};
  for (int vuelta = 0; vuelta < 16 && conversion.numero < pedazos_de(conversion.tamano); ++vuelta) {
    unsigned long error = 0;
    const auto claro = disco::leer_pedazo(conversion.origen, en_claro, nullptr, conversion.numero, error);
    if (!claro || !disco::escribir_pedazo(conversion.destino, cifrada, &*conversion.clave, conversion.numero,
                                          claro->bytes(), error)) {
      soltar_conversion(false);
      return false;
    }
    ++conversion.numero;
  }
  if (conversion.numero < pedazos_de(conversion.tamano)) {
    return true;
  }
  const bool asentado = conversion.destino.asentar();
  conversion.origen.cerrar();
  conversion.destino.cerrar();
  const std::wstring temporal = opciones_.carpeta + L"\\" + nombre_con(conversion.id, kExtensionTemporal);
  if (!asentado || MoveFileExW(temporal.c_str(), ruta_de(conversion.id).c_str(),
                               MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == 0) {
    soltar_conversion(true);
    return false;
  }
  encontrado->second.cifrado = true;
  guardar_en_base(encontrado->second);
  convirtiendo_.reset();
  return !por_cifrar_.empty();
}

void Puesto::rechazar(Conexion& conexion, std::uint32_t numero, protocolo::MotivoNegado motivo) {
  responder(conexion, protocolo::Rechazada{numero, motivo});
}

Puesto::Transferencia* Puesto::buscar(Conexion& conexion, std::uint32_t numero) {
  const auto encontrada = std::find_if(conexion.transferencias.begin(), conexion.transferencias.end(),
                                       [numero](const Transferencia& una) { return una.numero == numero; });
  return encontrada == conexion.transferencias.end() ? nullptr : &*encontrada;
}

std::size_t Puesto::contar(bool subidas, const ClaveDeUsuario* clave, const std::uint32_t* ip) const {
  std::size_t cuantas = 0;
  for (const auto& [id, conexion] : conexiones_) {
    if ((clave != nullptr && conexion.clave != *clave) || (ip != nullptr && conexion.ip != *ip)) {
      continue;
    }
    cuantas += static_cast<std::size_t>(
        std::count_if(conexion.transferencias.begin(), conexion.transferencias.end(),
                      [subidas](const Transferencia& una) { return una.subida == subidas; }));
  }
  return cuantas;
}

bool Puesto::es_identidad_nueva(const Conexion& conexion, std::uint64_t ahora_ms) const {
  return conexion.permiso.identidad_creada_ms != 0 &&
         ahora_ms < conexion.permiso.identidad_creada_ms + ms_de(opciones_.edad_de_identidad_nueva);
}

void Puesto::soltar(Conexion& conexion, Transferencia& transferencia, bool borrar_subida) {
  const protocolo::IdArchivo id = transferencia.id;
  const bool subida = transferencia.subida;
  const bool plana = transferencia.plana;
  transferencia.archivo.cerrar();
  const auto encontrado = archivos_.find(id);
  if (encontrado != archivos_.end() && !plana) {
    if (subida && borrar_subida) {
      por_borrar(encontrado->second);
    } else if (!subida && encontrado->second.abiertos > 0) {
      --encontrado->second.abiertos;
    }
  }
  const auto lugar = std::find_if(conexion.transferencias.begin(), conexion.transferencias.end(),
                                  [&transferencia](const Transferencia& una) { return &una == &transferencia; });
  if (lugar != conexion.transferencias.end()) {
    conexion.transferencias.erase(lugar);
  }
}

std::size_t Puesto::en_vuelo() const {
  std::size_t total = 0;
  for (const auto& [id, conexion] : conexiones_) {
    for (const Transferencia& una : conexion.transferencias) {
      if (!una.subida) {
        total += static_cast<std::size_t>((una.siguiente - una.confirmado + protocolo::kBytesPedazo - 1) /
                                          protocolo::kBytesPedazo);
      }
    }
  }
  return total;
}

std::uint64_t Puesto::ritmo_permitido() const {
  const std::uint64_t fijo =
      reglas_.config.velocidad < protocolo::kVelocidades.size() ? protocolo::kVelocidades[reglas_.config.velocidad] : 0;
  const std::uint64_t frenado = freno_.frenado ? freno_.por_segundo : 0;
  if (fijo == 0 || frenado == 0) {
    return fijo + frenado;
  }
  return std::min(fijo, frenado);
}

void Puesto::actualizar_ritmo(Instante ahora) {
  const std::uint64_t ritmo = ritmo_permitido();
  if (cubo_.por_segundo != ritmo) {
    const bool sin_tope_antes = cubo_.por_segundo == 0;
    cubo_.por_segundo = ritmo;
    cubo_.rafaga = ritmo == 0 ? 0 : std::max<std::uint64_t>(ritmo / 4, 2 * protocolo::kBytesPedazo);
    cubo_.disponibles = ritmo == 0      ? 0.0
                        : sin_tope_antes ? static_cast<double>(cubo_.rafaga)
                                         : std::min(cubo_.disponibles, static_cast<double>(cubo_.rafaga));
  }
  velocidad::recargar(cubo_, micros(ahora));
}

std::uint64_t Puesto::umbral_de_lentitud() const {
  const std::uint64_t ritmo = ritmo_permitido();
  const auto cuantas = static_cast<std::uint64_t>(std::max<std::size_t>(1, transferencias()));
  return ritmo == 0 ? opciones_.velocidad_minima : std::min(opciones_.velocidad_minima, ritmo / cuantas / 2);
}

void Puesto::demora(std::uint32_t ms, Instante ahora) {
  if (!freno_.frenado) {
    freno_.por_segundo = std::max(ritmo_medido_, opciones_.freno.minimo_por_segundo);
  }
  velocidad::medir(freno_, opciones_.freno, ms, pasan_archivos(), micros(ahora));
  if (!freno_.frenado) {
    freno_.por_segundo = 0;
  }
  actualizar_ritmo(ahora);
}

bool Puesto::pasan_archivos() const {
  return std::any_of(conexiones_.begin(), conexiones_.end(), [](const auto& una) {
    return std::any_of(una.second.transferencias.begin(), una.second.transferencias.end(),
                       [](const Transferencia& transferencia) { return !transferencia.rehaciendo; });
  });
}

std::size_t Puesto::transferencias() const {
  std::size_t total = 0;
  for (const auto& una : conexiones_) {
    total += una.second.transferencias.size();
  }
  return total;
}

}
