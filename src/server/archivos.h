#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#include <gsl/gsl>
#include <mbedtls/sha256.h>

#include "common/antivirus/antivirus.h"
#include "common/carpeta_de_archivos.h"
#include "common/cifrado/boveda.h"
#include "common/cifrado/secreto.h"
#include "common/cifrado/tls.h"
#include "common/protocol/marcos.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/transferencias.h"
#include "common/red/red.h"
#include "common/velocidad.h"
#include "server/almacen.h"
#include "server/base.h"
#include "server/permisos.h"
#include "server/proteccion.h"

namespace ventrik::servidor {

struct BaseParaCompartir {
  std::wstring ruta;
  std::uint64_t tamano = 0;
  protocolo::HuellaArchivo huella{};
};

struct ContextoDelAntivirus {
  std::wstring carpeta_de_analisis;
  std::function<bool()> alguien_en_la_voz;
};

struct HuellaDeBase {
  std::uint32_t version = 0;
  std::uint64_t tamano = 0;
  protocolo::HuellaArchivo huella{};
};

using HuellasDeBase = std::array<HuellaDeBase, 3>;

constexpr std::uint64_t kActualizarBaseCadaMs = 24ull * 60 * 60 * 1000;
constexpr std::uint64_t kActualizarBaseIgualMs = 48ull * 60 * 60 * 1000;
constexpr std::uint64_t kReintentarBaseMs = 60ull * 60 * 1000;

struct OpcionesArchivos {
  std::wstring carpeta;
  std::uint8_t pedazos_en_vuelo = static_cast<std::uint8_t>(protocolo::kMaximoPedazosEnVuelo);
  std::size_t pedazos_en_vuelo_total = 64;
  std::size_t subidas_por_persona = 1;
  std::size_t bajadas_por_persona = 2;
  std::size_t a_medias_por_persona = 2;
  std::size_t subidas_por_hora = 30;
  std::uint64_t bytes_por_persona = 5ull << 30;
  std::size_t subidas_por_persona_nueva = 1;
  std::size_t bajadas_por_persona_nueva = 1;
  std::size_t a_medias_por_persona_nueva = 1;
  std::size_t subidas_por_hora_nueva = 5;
  std::uint64_t bytes_por_persona_nueva = 500ull << 20;
  std::chrono::hours edad_de_identidad_nueva{24};
  std::size_t subidas_por_ip = 2;
  std::size_t bajadas_por_ip = 4;
  std::size_t subidas_en_total = 8;
  std::size_t bajadas_en_total = 16;
  std::size_t conexiones_por_ip = 8;
  std::size_t maximo_archivos = 20000;
  std::uint64_t maximo_guardado = 20ull << 30;
  std::uint32_t por_ciento_del_disco = 10;
  std::uint64_t libre_minimo = 2ull << 30;
  std::size_t cuarentena_archivos = 64;
  std::uint64_t cuarentena_bytes = 4ull << 30;
  std::size_t tanda_archivos = 16;
  std::uint64_t tanda_bytes = 256ull << 20;
  std::chrono::seconds inactividad{30};
  std::chrono::hours a_medias_vencen{24};
  std::chrono::seconds ventana_de_lentitud{60};
  std::uint64_t velocidad_minima = 4096;
  std::size_t bloqueos_para_frenar = 3;
  std::size_t bloqueos_de_windows_para_frenar = 6;
  std::chrono::hours ventana_de_bloqueos{1};
  std::chrono::hours sin_subir_tras_bloqueos{24};
  std::chrono::hours entre_avisos{1};
  std::chrono::minutes reintentar_borrado{1};
  std::chrono::hours buscar_por_borrar{1};
  std::chrono::milliseconds espera_para_revisar{1500};
  std::size_t bases_por_dia = 3;
  std::size_t maximo_salida = 1024 * 1024;
  int bufer_de_socket = 64 * 1024;
  velocidad::OpcionesFreno freno;
  std::function<std::unique_ptr<antivirus::Antivirus>(const ContextoDelAntivirus&)> antivirus;
  std::function<antivirus::Actualizacion(const ContextoDelAntivirus&, antivirus::InformeDeActualizacion&)> actualizar_base;
  std::function<std::optional<BaseParaCompartir>(protocolo::BaseDeVirus, std::uint32_t)> base_de_virus;
  std::function<bool(std::uint64_t& libre, std::uint64_t& total)> medir_disco;
};

struct PermisoDeArchivos {
  Persona persona;
  bool restringida = false;
  std::uint64_t identidad_creada_ms = 0;
};

inline bool operator==(const PermisoDeArchivos& a, const PermisoDeArchivos& b) {
  return a.persona.dueno == b.persona.dueno && a.persona.admin == b.persona.admin &&
         a.persona.canal == b.persona.canal && a.restringida == b.restringida &&
         a.identidad_creada_ms == b.identidad_creada_ms;
}

struct ReglasDeArchivos {
  protocolo::ConfigDeArchivos config;
  bool cifrar = false;
  bool antivirus = false;
  bool rechaza_comprimidos = false;
  bool comparte_base = false;
};

struct ConexionEntregada {
  std::uint32_t control = 0;
  ClaveDeUsuario clave{};
  red::Direccion origen;
  red::Socket socket;
  std::unique_ptr<cifrado::SesionTls> tls;
  protocolo::Ensamblador ensamblador{protocolo::kMaximoCuerpo};
  std::vector<std::uint8_t> sobrante;
  std::vector<std::uint8_t> salida;
  PermisoDeArchivos permiso;
};

struct ParaPublicar {
  protocolo::IdArchivo id{};
  std::uint32_t canal = 0;
  ClaveDeUsuario autor{};
  protocolo::Adjunto adjunto;
};

struct EstadoParaElAutor {
  ClaveDeUsuario autor{};
  protocolo::EstadoDeArchivo estado;
};

struct AvisoDeBloqueo {
  ClaveDeUsuario autor{};
  std::string detalle;
};

struct ArchivosCerrados {
  std::uint32_t control = 0;
};

struct BaseDeVirusRevisada {
  antivirus::Actualizacion resultado = antivirus::Actualizacion::fallo;
  std::string detalle;
};

using NovedadDeArchivos =
    std::variant<ParaPublicar, EstadoParaElAutor, AvisoDeBloqueo, ArchivosCerrados, BaseDeVirusRevisada>;

struct PedidoDeAnalisis {
  protocolo::IdArchivo id{};
  std::wstring ruta;
  std::wstring copia;
  std::uint64_t tamano = 0;
  std::optional<cifrado::Secreto> clave;
};

struct Analizado {
  protocolo::IdArchivo id{};
  antivirus::Resultado resultado;
};

class Puesto;

struct EntornoDeArchivos {
  std::function<bool(ServicioBase::Trabajo)> pedir_a_la_base;
  std::function<void(std::function<void(Puesto&)>)> en_mi_hilo;
  std::function<void(NovedadDeArchivos)> avisar;
  std::function<std::uint64_t()> ahora_ms;
};

namespace disco {
constexpr unsigned long kBloqueadoPorWindows = 225;
constexpr unsigned long kBorradoPorWindows = 226;

bool es_del_antivirus_de_windows(unsigned long error);
bool no_existe(unsigned long error);
bool lo_comio_windows(const std::wstring& ruta, unsigned long error);

class Archivo {
 public:
  Archivo() = default;
  ~Archivo();
  Archivo(Archivo&& otro) noexcept;
  Archivo& operator=(Archivo&& otro) noexcept;
  Archivo(const Archivo&) = delete;
  Archivo& operator=(const Archivo&) = delete;

  static Archivo abrir_para_leer(const std::wstring& ruta, unsigned long& error);
  static Archivo crear(const std::wstring& ruta, unsigned long& error);
  static Archivo abrir_para_seguir(const std::wstring& ruta, unsigned long& error);

  bool valido() const;
  bool leer_en(std::uint64_t lugar, gsl::span<std::uint8_t> destino, unsigned long& error);
  bool escribir_en(std::uint64_t lugar, gsl::span<const std::uint8_t> datos, unsigned long& error);
  std::optional<std::uint64_t> largo() const;
  bool cortar_en(std::uint64_t largo);
  bool asentar();
  void cerrar();

 private:
  explicit Archivo(void* manija) : manija_(manija) {}
  void* manija_ = nullptr;
};

bool borrar(const std::wstring& ruta, unsigned long& error);
std::optional<CabeceraAlmacen> leer_cabecera_de(Archivo& archivo, unsigned long& error);
std::optional<cifrado::Secreto> leer_pedazo(Archivo& archivo, const CabeceraAlmacen& cabecera,
                                            const cifrado::Secreto* clave, std::uint64_t numero, unsigned long& error);
bool escribir_pedazo(Archivo& archivo, const CabeceraAlmacen& cabecera, const cifrado::Secreto* clave,
                     std::uint64_t numero, gsl::span<const std::uint8_t> claro, unsigned long& error);
bool medir_disco(const std::wstring& carpeta, std::uint64_t& libre, std::uint64_t& total);
std::vector<std::wstring> nombres_en(const std::wstring& carpeta);
}

class Huella {
 public:
  Huella();
  ~Huella();
  Huella(const Huella&) = delete;
  Huella& operator=(const Huella&) = delete;
  void reiniciar();
  void sumar(gsl::span<const std::uint8_t> datos);
  protocolo::HuellaArchivo terminar();

 private:
  mbedtls_sha256_context contexto_;
};

std::string detalle_de_bloqueo(std::size_t cuenta, std::string_view firma);
antivirus::Resultado revisar_copia(antivirus::Resultado resultado, const std::wstring& copia);

bool toca_actualizar_la_base(std::uint64_t ahora_ms, std::uint64_t fecha_base_ms, std::uint64_t proxima_ms,
                             bool alguien_en_la_voz);
std::optional<protocolo::HuellaArchivo> huella_de_archivo(const std::wstring& ruta, std::uint64_t tamano);
std::optional<BaseParaCompartir> base_para_compartir(const std::wstring& carpeta_base, protocolo::BaseDeVirus cual,
                                                     std::uint32_t version_que_tengo, HuellasDeBase& recordadas);
void usar_clamav(OpcionesArchivos& opciones, antivirus::Opciones clamav, bool con_freshclam);

class Puesto {
 public:
  Puesto(OpcionesArchivos opciones, EntornoDeArchivos entorno);
  ~Puesto();
  Puesto(const Puesto&) = delete;
  Puesto& operator=(const Puesto&) = delete;

  bool arrancar(std::vector<ArchivoGuardado> guardados, std::optional<cifrado::Boveda> maestra, ReglasDeArchivos reglas,
                std::vector<Canal> canales, std::uint64_t ahora_ms);

  bool abrir(std::uint32_t conexion, std::uint32_t control, const ClaveDeUsuario& clave, std::uint32_t ip,
             PermisoDeArchivos permiso, Instante ahora);
  void atender(std::uint32_t conexion, const protocolo::Marco& marco, Instante ahora);
  void producir(std::uint32_t conexion, Instante ahora);
  void cerrar(std::uint32_t conexion);
  bool puede_leer(std::uint32_t conexion, Instante ahora);
  bool hay_que_cerrar(std::uint32_t conexion) const;
  std::vector<std::uint8_t>* salida(std::uint32_t conexion);
  std::vector<std::uint32_t> conexiones_de_control(std::uint32_t control) const;

  void permiso(std::uint32_t control, PermisoDeArchivos permiso);
  void canales(std::vector<Canal> canales);
  void reglas(ReglasDeArchivos reglas);
  void demora(std::uint32_t ms, Instante ahora);
  void publicado(const protocolo::IdArchivo& id, bool bien);
  void marcar_por_borrar(const std::vector<protocolo::IdArchivo>& ids);
  std::vector<PedidoDeAnalisis> para_analizar();
  void analizados(std::vector<Analizado> resultados);

  Instante revisar(Instante ahora);
  bool pasan_archivos() const;
  std::size_t transferencias() const;
  std::uint64_t ritmo_permitido() const;

 private:
  struct Guardado {
    protocolo::IdArchivo id{};
    std::uint32_t canal = 0;
    ClaveDeUsuario autor{};
    std::uint64_t tamano = 0;
    protocolo::EstadoArchivo estado = protocolo::EstadoArchivo::subiendo;
    bool cifrado = false;
    std::uint32_t generacion = 1;
    std::optional<protocolo::NumeroDeSubida> retomar;
    std::uint64_t creado_ms = 0;
    std::uint64_t cambiado_ms = 0;
    DatosDelArchivo datos;
    bool publicando = false;
    protocolo::EstadoArchivo destino = protocolo::EstadoArchivo::sin_analizar;
    bool en_cuarentena = false;
    int abiertos = 0;
    std::uint64_t proximo_borrado_ms = 0;
  };

  struct Transferencia {
    std::uint32_t numero = 0;
    bool subida = true;
    bool plana = false;
    bool rehaciendo = false;
    protocolo::IdArchivo id{};
    std::uint64_t tamano = 0;
    std::uint64_t siguiente = 0;
    std::uint64_t confirmado = 0;
    CabeceraAlmacen cabecera;
    disco::Archivo archivo;
    std::optional<cifrado::Secreto> clave;
    std::unique_ptr<Huella> huella;
    protocolo::HuellaArchivo esperada{};
    std::vector<std::uint8_t> primeros;
    Instante ventana_desde{};
    std::uint64_t bytes_en_ventana = 0;
  };

  struct Conexion {
    std::uint32_t control = 0;
    ClaveDeUsuario clave{};
    std::uint32_t ip = 0;
    PermisoDeArchivos permiso;
    std::vector<Transferencia> transferencias;
    std::vector<std::uint8_t> salida;
    Instante ultimo_uso{};
    bool cerrar = false;
  };

  struct Conversion {
    protocolo::IdArchivo id{};
    disco::Archivo origen;
    disco::Archivo destino;
    std::uint64_t tamano = 0;
    std::uint64_t numero = 0;
    std::optional<cifrado::Secreto> clave;
  };

  struct Autor {
    std::deque<std::uint64_t> subidas_ms;
    std::deque<std::uint64_t> bloqueos_ms;
    std::deque<std::uint64_t> bloqueos_de_windows_ms;
    std::uint64_t sin_subir_hasta_ms = 0;
    std::uint64_t ultimo_aviso_ms = 0;
    std::size_t avisos_juntados = 0;
    std::string ultima_firma;
    std::uint64_t dia_de_bases = 0;
    std::size_t bases_hoy = 0;
  };

  template <typename Mensaje>
  void responder(Conexion& conexion, const Mensaje& mensaje);
  void rechazar(Conexion& conexion, std::uint32_t numero, protocolo::MotivoNegado motivo);
  void subir(Conexion& conexion, const protocolo::Subir& pedido, Instante ahora);
  void retomar(Conexion& conexion, const protocolo::Subir& pedido, Instante ahora);
  void pedazo(Conexion& conexion, protocolo::Pedazo& pedazo, Instante ahora);
  void recibido_hasta(Conexion& conexion, const protocolo::RecibidoHasta& recibido);
  void bajar(Conexion& conexion, const protocolo::Bajar& pedido, Instante ahora);
  void pedir_base(Conexion& conexion, const protocolo::PedirBaseDeVirus& pedido, Instante ahora);
  void cancelar(Conexion& conexion, std::uint32_t numero);
  void terminar_subida(Conexion& conexion, Transferencia& subida);
  void rehacer_huella(Conexion& conexion, Transferencia& subida);
  void decidir(Guardado& archivo);
  void publicar(Guardado& archivo, protocolo::EstadoArchivo estado);
  void no_publicar(Guardado& archivo, protocolo::EstadoArchivo estado);
  void bloquear(Guardado& archivo, protocolo::EstadoArchivo estado, const std::string& firma);
  void avisar_al_autor(const Guardado& archivo, protocolo::EstadoArchivo estado);
  void por_borrar(Guardado& archivo);
  void borrar_pendientes(std::uint64_t ahora_ms);
  void limpiar_al_arrancar(std::uint64_t ahora_ms);
  bool guardar_en_base(const Guardado& archivo);
  void cambiar_estado_en_base(const protocolo::IdArchivo& id, protocolo::EstadoArchivo estado);
  std::optional<std::vector<std::uint8_t>> datos_para_la_base(const Guardado& archivo) const;
  std::optional<cifrado::Secreto> clave_de(const protocolo::IdArchivo& id) const;
  std::wstring ruta_de(const protocolo::IdArchivo& id) const;
  std::optional<protocolo::MotivoNegado> revisar_lugar(const Conexion& conexion, std::uint64_t tamano,
                                                       std::uint64_t ahora_ms);
  bool es_identidad_nueva(const Conexion& conexion, std::uint64_t ahora_ms) const;
  bool cuarentena_llena(std::uint64_t tamano) const;
  std::size_t contar(bool subidas, const ClaveDeUsuario* clave, const std::uint32_t* ip) const;
  void soltar(Conexion& conexion, Transferencia& transferencia, bool borrar_subida);
  Transferencia* buscar(Conexion& conexion, std::uint32_t numero);
  void cortar_lentas(Instante ahora);
  void avisos_pendientes(std::uint64_t ahora_ms);
  void contar_bloqueo(const ClaveDeUsuario& autor, const std::string& firma, std::uint64_t ahora_ms, bool de_windows);
  std::uint64_t umbral_de_lentitud() const;
  std::size_t en_vuelo() const;
  void actualizar_ritmo(Instante ahora);
  void encolar_para_cifrar();
  bool cifrar_viejos();
  void soltar_conversion(bool reintentar);

  OpcionesArchivos opciones_;
  EntornoDeArchivos entorno_;
  std::optional<cifrado::Boveda> maestra_;
  ReglasDeArchivos reglas_;
  std::vector<Canal> canales_;
  std::map<protocolo::IdArchivo, Guardado> archivos_;
  std::map<std::uint32_t, Conexion> conexiones_;
  std::map<ClaveDeUsuario, Autor> autores_;
  std::deque<protocolo::IdArchivo> cuarentena_;
  std::vector<protocolo::IdArchivo> borrar_;
  std::deque<protocolo::IdArchivo> por_cifrar_;
  std::optional<Conversion> convirtiendo_;
  velocidad::Cubo cubo_;
  velocidad::Freno freno_;
  std::uint64_t bytes_del_segundo_ = 0;
  std::uint64_t ritmo_medido_ = 0;
  Instante segundo_desde_{};
  std::uint64_t proxima_busqueda_ms_ = 0;
  bool listo_ = false;
};

template <typename Mensaje>
void Puesto::responder(Conexion& conexion, const Mensaje& mensaje) {
  std::vector<std::uint8_t> marco;
  if (!protocolo::armar_mensaje(mensaje, marco) || conexion.salida.size() + marco.size() > opciones_.maximo_salida) {
    conexion.cerrar = true;
    return;
  }
  conexion.salida.insert(conexion.salida.end(), marco.begin(), marco.end());
}

class Archivos {
 public:
  Archivos(OpcionesArchivos opciones, std::function<bool(ServicioBase::Trabajo)> pedir_a_la_base,
           const red::Despertador& despertar_servidor);
  ~Archivos();
  Archivos(const Archivos&) = delete;
  Archivos& operator=(const Archivos&) = delete;

  bool arrancar(std::vector<ArchivoGuardado> guardados, std::optional<cifrado::Boveda> maestra, ReglasDeArchivos reglas,
                std::vector<Canal> canales);

  void entregar(ConexionEntregada conexion);
  void permiso(std::uint32_t control, PermisoDeArchivos permiso);
  void canales(std::vector<Canal> canales);
  void cerrar(std::uint32_t control);
  void reglas(ReglasDeArchivos reglas);
  void demora(std::uint32_t ms);
  void publicado(const protocolo::IdArchivo& id, bool bien);
  void en_mi_hilo(std::function<void(Puesto&)> tarea);
  std::vector<NovedadDeArchivos> novedades();
  void avisar(NovedadDeArchivos novedad);
  void en_la_voz(bool hay) { voz_->store(hay, std::memory_order_relaxed); }

  bool pasan_archivos() const { return pasan_.load(std::memory_order_relaxed); }
  protocolo::EstadoAntivirus estado_antivirus() const {
    return static_cast<protocolo::EstadoAntivirus>(estado_antivirus_.load(std::memory_order_relaxed));
  }
  std::uint64_t fecha_de_la_base_ms() const { return fecha_base_.load(std::memory_order_relaxed); }
  bool freshclam_avisa_vieja() const { return vieja_.load(std::memory_order_relaxed); }

 private:
  struct Abierta {
    std::uint32_t id = 0;
    std::uint32_t control = 0;
    std::uint32_t ip = 0;
    red::Socket socket;
    std::unique_ptr<cifrado::SesionTls> tls;
    protocolo::Ensamblador ensamblador{protocolo::kMaximoCuerpo};
    std::vector<std::uint8_t> enviando;
    std::size_t enviado = 0;
    bool quiere_escribir = false;
    bool datos_guardados = false;
    bool terminar = false;
  };

  struct Analista {
    std::mutex candado;
    std::deque<PedidoDeAnalisis> cola;
    std::vector<Analizado> listos;
    std::unique_ptr<antivirus::Antivirus> antivirus;
    std::function<std::unique_ptr<antivirus::Antivirus>(const ContextoDelAntivirus&)> fabrica;
    std::function<antivirus::Actualizacion(const ContextoDelAntivirus&, antivirus::InformeDeActualizacion&)> actualizar_base;
    ContextoDelAntivirus contexto;
    const red::Despertador* despertar = nullptr;
    std::atomic<std::uint8_t>* estado = nullptr;
    std::atomic<std::uint64_t>* fecha = nullptr;
    std::atomic<bool>* vieja = nullptr;
    std::optional<BaseDeVirusRevisada> revisada;
    std::size_t tanda_archivos = 16;
    std::uint64_t tanda_bytes = 0;
    std::uint64_t proxima_actualizacion_ms = 0;
    std::chrono::milliseconds espera_para_revisar{0};
    bool trabajando = false;
    bool abandonado = false;
    bool actualizar = false;
  };

  void correr(std::vector<ArchivoGuardado> guardados, std::optional<cifrado::Boveda> maestra, ReglasDeArchivos reglas,
              std::vector<Canal> canales);
  bool tomar_ordenes();
  void avanzar(Abierta& abierta, Instante ahora);
  void enviar(Abierta& abierta);
  void quitar_terminadas();
  void analizar(Instante ahora);
  static void trabajar(std::shared_ptr<Analista> analista);
  static void crear_antivirus(Analista& analista);
  static void publicar_estado(Analista& analista);
  static void actualizar(Analista& analista);

  OpcionesArchivos opciones_;
  std::function<bool(ServicioBase::Trabajo)> pedir_a_la_base_;
  const red::Despertador& despertar_servidor_;
  red::Despertador despertador_;
  std::unique_ptr<Puesto> puesto_;
  std::vector<std::unique_ptr<Abierta>> abiertas_;
  std::uint32_t proxima_ = 1;
  std::mutex candado_;
  std::deque<std::function<void(Puesto&)>> tareas_;
  std::deque<ConexionEntregada> entregadas_;
  std::vector<std::uint32_t> cerrar_controles_;
  std::deque<NovedadDeArchivos> novedades_;
  bool terminar_ = false;
  std::atomic<bool> pasan_{false};
  std::atomic<std::uint8_t> estado_antivirus_{0};
  std::atomic<std::uint64_t> fecha_base_{0};
  std::atomic<bool> vieja_{false};
  std::shared_ptr<std::atomic<bool>> voz_ = std::make_shared<std::atomic<bool>>(false);
  bool con_antivirus_ = false;
  std::shared_ptr<Analista> analista_;
  std::thread hilo_;
};

}
