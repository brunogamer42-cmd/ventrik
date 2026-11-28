#pragma once

#include <array>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "common/cifrado/secreto.h"
#include "common/cifrado/sobre.h"
#include "common/niveles.h"
#include "common/protocol/directorio_config.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"

struct sqlite3;
struct sqlite3_stmt;

namespace ventrik::servidor {
enum class Retencion : std::uint8_t { siempre = 0, dias_30 = 1, dias_7 = 2, no_guardar = 3 };

constexpr std::size_t kMaximoUsuariosGuardados = 20000;
constexpr std::size_t kMaximoEquiposPorUsuario = 16;
constexpr std::uint64_t kMsPorDia = 24ull * 60 * 60 * 1000;
constexpr std::uint64_t kDiasSinVolver = 180;
constexpr std::uint64_t kDiasDeUnaSolaVez = 30;
constexpr std::uint64_t kDiasParaDesalojar = 7;
constexpr std::size_t kMaximoAvisosPorUsuario = 100;
constexpr std::size_t kMaximoRegistroPorTipo = 1500;
constexpr std::size_t kMaximoPedidosEnCola = 4096;
constexpr std::size_t kMaximoGeneracionesSueltas = 10000;
using ClaveDeUsuario = std::array<std::uint8_t, protocolo::kBytesClavePublica>;
using Equipo = std::array<std::uint8_t, protocolo::kBytesEquipo>;
using LecturaDeRed = std::optional<protocolo::ConfigDeRed>;
using LecturaDeLista = std::optional<protocolo::ConfigDeLista>;
using CuentaDeInvitaciones = std::optional<std::size_t>;

struct UsuarioGuardado {
  ClaveDeUsuario clave{};
  std::string nombre;
  bool dueno = false;
  bool admin = false;
  std::uint64_t creado_ms = 0;
  std::uint64_t visto_ms = 0;
  std::uint32_t entradas = 0;
};

constexpr std::size_t kBytesSegundoPasoSellado =
    cifrado::kBytesNonce + protocolo::kBytesSecretoSegundoPaso + cifrado::kBytesEtiqueta;
constexpr std::uint32_t kFallasDeSegundoPaso = 10;

struct SegundoPasoGuardado {
  ClaveDeUsuario clave{};
  std::vector<std::uint8_t> sellado;
  std::uint64_t paso = 0;
  std::uint32_t fallas = 0;
  std::uint64_t desde_ms = 0;
};

constexpr std::size_t kMaximoLlavesPorUsuario = 8;

struct LlaveGuardada {
  cifrado::LlavePublica llave;
  std::uint32_t contador = 0;
  bool confirmada = false;
};

struct LlavesDeUsuario {
  ClaveDeUsuario clave{};
  std::uint32_t generacion = 0;
  std::vector<LlaveGuardada> llaves;
};

struct ArchivoGuardado {
  protocolo::IdArchivo id{};
  std::uint32_t canal = 0;
  ClaveDeUsuario autor{};
  std::uint64_t tamano = 0;
  protocolo::EstadoArchivo estado = protocolo::EstadoArchivo::subiendo;
  std::vector<std::uint8_t> datos;
  bool cifrado = false;
  std::uint32_t generacion = 1;
  std::optional<protocolo::NumeroDeSubida> retomar;
  std::uint64_t creado_ms = 0;
  std::uint64_t cambiado_ms = 0;
};

constexpr std::size_t kMaximoBytesDatosArchivo = 2048;

struct AvisosPendientes {
  std::vector<protocolo::AvisoDeSeguridad> lista;
  std::int64_t hasta = 0;
};

struct InvitacionNueva {
  std::array<std::uint8_t, 32> secreto{};
  std::optional<std::array<std::uint8_t, 32>> codigo;
  ClaveDeUsuario creador{};
  std::uint64_t creada_ms = 0;
  std::uint64_t vence_ms = 0;
  std::uint16_t usos_maximos = 0;
  bool sin_contrasena = false;
  bool temporal = false;
  bool un_solo_uso = false;
  std::optional<std::array<std::uint8_t, protocolo::kBytesHuellaLenta>> huella_lenta;
  std::array<std::uint8_t, protocolo::kBytesPruebaLenta> prueba_lenta{};
};

struct InvitacionGuardada {
  std::uint32_t id = 0;
  ClaveDeUsuario creador{};
  std::optional<ClaveDeUsuario> usada_por;
  std::uint64_t creada_ms = 0;
  std::uint64_t vence_ms = 0;
  std::uint16_t usos_maximos = 0;
  std::uint16_t usos = 0;
  bool sin_contrasena = false;
  bool temporal = false;
  bool un_solo_uso = false;
  bool anulada = false;
};

struct HuellaLentaGuardada {
  std::array<std::uint8_t, protocolo::kBytesHuellaLenta> huella_lenta{};
  std::uint64_t vence_ms = 0;
  std::array<std::uint8_t, protocolo::kBytesPruebaLenta> prueba{};
};

enum class UsoDeInvitacion : std::uint8_t { usada, no_existe, vencida, gastada, error };

struct ResultadoDeUso {
  UsoDeInvitacion uso = UsoDeInvitacion::error;
  std::uint32_t id = 0;
  bool sin_contrasena = false;
  bool temporal = false;
};

struct ReenvioUpnp {
  std::uint16_t puerto_externo = 0;
  bool udp = false;
  std::string ip_interna;
  std::uint16_t puerto_interno = 0;
  std::uint64_t vence_ms = 0;
};

bool esta_vencido(const UsuarioGuardado& usuario, std::uint64_t ahora_ms);
bool se_puede_desalojar(const UsuarioGuardado& usuario, std::uint64_t ahora_ms);
std::optional<bool> tiene_datos_guardados(const std::wstring& archivo);

using protocolo::kCanalGeneral;

class Base {
 public:
  static std::unique_ptr<Base> abrir(const std::wstring& archivo, const std::string& nombre_general,
                                     cifrado::Secreto clave_historial = {}, cifrado::Secreto clave_archivos = {});
  ~Base();
  Base(const Base&) = delete;
  Base& operator=(const Base&) = delete;

  std::vector<protocolo::CanalInfo> canales();
  std::optional<std::uint32_t> crear_canal(const std::string& nombre,
                                           protocolo::TipoCanal tipo = protocolo::TipoCanal::voz,
                                           bool solo_admins = false);
  bool cambiar_canal(std::uint32_t id, const std::string& nombre, bool solo_admins);
  bool borrar_canal(std::uint32_t id);

  std::optional<std::uint64_t> guardar_mensaje(std::uint32_t canal, std::uint32_t numero,
                                               const std::string& autor, std::uint64_t hora_ms,
                                               const std::string& texto, bool guardar = true);
  protocolo::Historial historial(const protocolo::PedirHistorial& pedido, std::size_t maximo_bytes);

  Retencion retencion();
  bool cambiar_retencion(Retencion retencion);
  bool historial_cifrado();
  bool cifrar_historial(bool cifrar);
  void borrar_viejos(std::uint64_t ahora_ms);

  std::optional<std::vector<UsuarioGuardado>> usuarios(std::uint64_t ahora_ms);
  bool guardar_usuario(const UsuarioGuardado& usuario);
  bool borrar_usuarios(const std::vector<ClaveDeUsuario>& claves);
  bool liberar_nombre(const std::string& nombre);
  bool anotar_equipo(const ClaveDeUsuario& clave, const Equipo& equipo, std::uint64_t ahora_ms, bool es_nuevo = false);
  std::optional<bool> conoce_equipo(const ClaveDeUsuario& clave, const Equipo& equipo);
  bool anotar(const protocolo::AvisoDeSeguridad& aviso);
  std::vector<protocolo::AvisoDeSeguridad> registro(std::size_t maximo);
  bool guardar_aviso(const ClaveDeUsuario& clave, const std::optional<Equipo>& salvo,
                     const protocolo::AvisoDeSeguridad& aviso);
  AvisosPendientes avisos_para(const ClaveDeUsuario& clave, const Equipo& equipo);
  bool entregados(const ClaveDeUsuario& clave, const Equipo& equipo, std::int64_t hasta);
  std::optional<bool> es_de_confianza(const ClaveDeUsuario& clave, const Equipo& equipo);
  bool confiar_equipos(const ClaveDeUsuario& clave, const std::optional<Equipo>& solo = std::nullopt);
  std::optional<std::vector<SegundoPasoGuardado>> segundos_pasos();
  bool guardar_segundo_paso(const SegundoPasoGuardado& guardado);
  bool quitar_segundo_paso(const ClaveDeUsuario& clave);
  std::optional<std::vector<LlavesDeUsuario>> llaves();
  std::optional<std::vector<LlavesDeUsuario>> generaciones_sueltas();
  bool guardar_llaves(const LlavesDeUsuario& llaves);
  bool leer_seguridad(std::optional<ventrik::Seguridad>& leida);
  bool guardar_seguridad(const ventrik::Seguridad& seguridad);
  bool quitar_dueno();
  std::string texto_guardado(const std::string& clave);
  bool guardar_texto(const std::string& clave, const std::string& valor);

  bool leer_config_de_archivos(protocolo::ConfigDeArchivos& config);
  bool guardar_config_de_archivos(const protocolo::ConfigDeArchivos& config);
  bool guardar_archivo(const ArchivoGuardado& archivo);
  std::optional<ArchivoGuardado> archivo(const protocolo::IdArchivo& id);
  std::optional<std::vector<ArchivoGuardado>> archivos_en(protocolo::EstadoArchivo estado);
  bool cambiar_estado_de_archivo(const protocolo::IdArchivo& id, protocolo::EstadoArchivo estado,
                                 std::uint64_t ahora_ms);
  bool borrar_fila_de_archivo(const protocolo::IdArchivo& id);
  std::optional<std::uint64_t> bytes_de_archivos(const std::optional<ClaveDeUsuario>& autor);
  std::optional<std::uint64_t> publicar_archivo(const protocolo::IdArchivo& id, protocolo::EstadoArchivo estado,
                                                std::uint32_t numero, const std::string& autor,
                                                std::uint64_t hora_ms);

  std::optional<std::uint32_t> crear_invitacion(const InvitacionNueva& nueva, std::uint64_t ahora_ms);
  std::vector<InvitacionGuardada> invitaciones(std::uint64_t ahora_ms);
  CuentaDeInvitaciones invitaciones_activas(std::uint64_t ahora_ms);
  bool anular_invitacion(std::uint32_t id, std::uint64_t ahora_ms);
  std::optional<InvitacionGuardada> buscar_invitacion(const std::array<std::uint8_t, 32>& hmac, bool es_codigo,
                                                      std::uint64_t ahora_ms);
  ResultadoDeUso usar_invitacion(const std::array<std::uint8_t, 32>& hmac, bool es_codigo,
                                 const ClaveDeUsuario& quien, std::uint64_t ahora_ms);
  bool devolver_invitacion(std::uint32_t id, const ClaveDeUsuario& quien);
  std::size_t borrar_invitaciones_vencidas(std::uint64_t ahora_ms);
  std::vector<HuellaLentaGuardada> huellas_lentas(std::uint64_t ahora_ms);
  LecturaDeRed leer_config_de_red();
  bool guardar_config_de_red(const protocolo::ConfigDeRed& config);
  LecturaDeLista leer_config_de_lista();
  bool guardar_config_de_lista(const protocolo::ConfigDeLista& config);
  std::vector<ReenvioUpnp> reenvios_upnp();
  bool anotar_reenvio_upnp(const ReenvioUpnp& reenvio);
  bool quitar_reenvio_upnp(std::uint16_t puerto_externo, bool udp);

  bool empezar_tanda();
  bool en_tanda() const;
  bool confirmar_tanda();
  void deshacer_lo_abierto();
  bool asentar();
  bool hay_sin_asentar() const;

 private:
  struct Llave {
    explicit Llave() = default;
  };

 public:
  Base(Llave, sqlite3* base, cifrado::Secreto clave_historial, cifrado::Secreto clave_archivos = {});

 private:
  enum class Sentencia : std::size_t {
    empezar,
    confirmar,
    deshacer,
    marcar,
    soltar,
    volver,
    contador,
    insertar,
    viejos,
    nuevos,
    total
  };

  bool es_su_hilo() const;
  bool limpiar_equipos_nuevos(const ClaveDeUsuario& clave);
  std::optional<protocolo::Adjunto> adjunto_de(gsl::span<const std::uint8_t> id);
  sqlite3_stmt* preparada(Sentencia cual);
  bool correr(Sentencia cual);

  sqlite3* base_;
  cifrado::Secreto clave_historial_;
  cifrado::Secreto clave_archivos_;
  unsigned long hilo_;
  std::array<sqlite3_stmt*, static_cast<std::size_t>(Sentencia::total)> preparadas_{};
  std::int64_t cambios_asentados_ = 0;
};

class ServicioBase {
 public:
  using Trabajo = std::function<std::function<void()>(Base&)>;

  ServicioBase() = default;
  ~ServicioBase();
  ServicioBase(const ServicioBase&) = delete;
  ServicioBase& operator=(const ServicioBase&) = delete;

  bool arrancar(std::wstring archivo, std::string nombre_general, const red::Despertador& despertador,
                cifrado::Secreto clave_historial = {}, cifrado::Secreto clave_archivos = {});
  bool pedir(Trabajo trabajo, bool sola = false);
  void limitar(std::size_t maximo);
  void atender_respuestas();

 private:
  void trabajar(std::wstring archivo, std::string nombre_general, cifrado::Secreto clave_historial,
                cifrado::Secreto clave_archivos);

  const red::Despertador* despertador_ = nullptr;
  std::mutex candado_;
  std::condition_variable hay_pedidos_;
  std::condition_variable abierta_;
  std::deque<std::pair<Trabajo, bool>> pedidos_;
  std::deque<std::function<void()>> respuestas_;
  std::size_t maximo_ = kMaximoPedidosEnCola;
  std::optional<bool> pudo_abrir_;
  bool terminar_ = false;
  std::thread hilo_;
};

}
