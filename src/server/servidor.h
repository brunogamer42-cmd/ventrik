#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "common/cifrado/codigo_dueno.h"
#include "common/cifrado/identidad.h"
#include "common/cifrado/tls.h"
#include "common/protocol/marcos.h"
#include "common/protocol/negociacion.h"
#include "common/protocol/pedidos.h"
#include "common/red/red.h"
#include "server/anotaciones.h"
#include "server/archivos.h"
#include "server/base.h"
#include "server/comprobador.h"
#include "server/contrasena.h"
#include "server/nodo_del_servidor.h"
#include "server/permisos.h"
#include "server/proteccion.h"
#include "server/prueba_de_puerto.h"
#include "server/puente_relay.h"
#include "server/red_local.h"
#include "server/upnp.h"
#include "server/voz.h"

namespace ventrik::servidor {
struct Opciones {
  red::Direccion escuchar{0, red::kPuertoPredeterminado};
  bool puerto_de_la_config = false;
  std::chrono::milliseconds tiempo_para_saludar{10000};
  std::chrono::milliseconds tiempo_para_la_llave{180000};
  std::size_t esperando_llave = 32;
  std::size_t esperando_llave_sin_conocer = 8;
  std::size_t pendientes_por_ip = 4;
  std::size_t pendientes_en_total = 64;
  std::size_t conexiones_por_ip = 16;
  std::size_t conexiones_maximas = 512;
  std::chrono::milliseconds tiempo_para_cerrar{5000};
  std::chrono::milliseconds inactividad{30000};
  std::size_t maximo_salida = 1024 * 1024;
  double rafaga_chat = 10;
  double chat_por_segundo = 1;
  double rafaga_pedidos = 20;
  double pedidos_por_segundo = 5;
  double rafaga_historial = 3;
  double historial_por_segundo = 1;
  double rafaga_entrar_a_la_voz = 5;
  double entrar_a_la_voz_por_segundo = 0.5;
  std::size_t maximo_identidades = kMaximoUsuariosGuardados;
  int identidades_nuevas_por_ip = 5;
  int identidades_nuevas_por_hora = 30;
  int reemplazos_por_identidad = 6;
  std::chrono::minutes ventana_de_reemplazos{10};
  std::size_t comprobaciones_en_cola = 4;
  std::size_t pedidos_en_la_base = kMaximoPedidosEnCola;
  std::chrono::milliseconds espera_tras_fallo{1000};
  std::chrono::seconds espera_maxima{300};
  std::uint32_t codigos_malos_por_minuto = 200;
  OpcionesProteccion proteccion;
  OpcionesVoz voz;
  protocolo::ConfigServidor protocolo;
  std::wstring archivo_base;
  std::wstring archivo_publico;
  std::string nombre_general;
  std::optional<cifrado::CodigoDueno> codigo_dueno;
  bool quitar_dueno = false;
  std::optional<std::string> poner_contrasena;
  std::optional<bool> cifrar_historial;
  std::optional<SegundoPaso> segundo_paso;
  std::optional<Seguridad> seguridad;
  std::string quitar_segundo_paso;
  std::string permitir_segundo_paso;
  bool en_xp = false;
  std::string liberar_nombre;
  std::string nombre_servidor;
  std::string nombre_de_fabrica = "Ventrik";
  cifrado::Cadena cadena;
  OpcionesArchivos archivos;
  std::chrono::seconds pase_vence{60};
  double rafaga_pases = 3;
  double pases_por_segundo = 0.2;
  std::chrono::milliseconds cada_cuanto_freno{1000};
  std::chrono::seconds olvidar_demora{60};
  std::uint32_t techo_demora_ms = 1000;
  std::uint32_t pings_sin_respuesta = 3;
  std::uint32_t percentil_demora = 50;
  std::wstring programa_upnp;
  std::wstring carpeta_upnp;
  std::string upnp_descripcion_url;
  std::chrono::milliseconds tiempo_para_comprobacion{5000};
#ifdef VENTRIK_CLASICA
  bool clasica = true;
#else
  bool clasica = false;
#endif
  OpcionesDeNodo nodo;
};

enum class Evento {
  conectada,
  desconectada,
  rechazo_cifrado,
  rechazo_saludo,
  tiempo_vencido,
  demasiadas_pendientes,
  demasiadas_por_ip,
  lleno,
  demasiado_rapido,
  bloqueada,
  rechazo_bloqueada,
  ocupado,
  presentada,
  salio,
  sin_respuesta,
  no_lee,
  codigo_incorrecto,
  voz_conectada,
  firma_invalida,
  dueno_reclamado,
  desplazada,
  error_base,
  contrasena_incorrecta,
  no_se_pudo_comprobar,
  admin_nombrado,
  admin_quitado,
  canal_borrado,
  nombre_liberado,
  equipo_nuevo,
  segundo_paso_incorrecto,
  segundo_paso_bloqueado,
  segundo_paso_configurado,
  segundo_paso_quitado,
  config_cambiada,
  maximo_en_xp,
  contrasena_rehecha,
  llave_clonada,
  segundo_paso_permitido,
  pase_invalido,
  archivo_bloqueado,
  base_actualizada,
  base_no_actualizada,
  base_sin_caja,
  lista_anotada,
  lista_negada,
  lista_sin_respuesta,
  comprobacion_respondida,
  lista_danada,
};

using Avisar = std::function<void(Evento, const red::Direccion&, const std::string&)>;

bool aplicar_en_la_base(Base& base, const Seguridad& seguridad);

struct MedidaDePing {
  std::uint64_t marca = 0;
  Instante enviado{};
  bool pendiente = false;
  bool contesta = false;
  std::uint32_t sin_respuesta = 0;
  std::uint32_t base_ms = 0;
  Instante base_desde{};
  std::uint32_t de_mas_ms = 0;
};

void ping_contestado(MedidaDePing& medida, std::uint64_t marca, Instante ahora, std::chrono::milliseconds olvidar,
                     std::uint32_t techo_ms);
std::optional<std::uint32_t> demora_de_la_vuelta(MedidaDePing& medida, Instante ahora, std::uint32_t techo_ms,
                                                 std::uint32_t sin_respuesta_maximo);
std::uint32_t percentil_de(std::vector<std::uint32_t> valores, std::uint32_t por_ciento);
std::uint32_t demora_por_ip(std::vector<std::pair<IpDeTope, std::uint32_t>> demoras, std::uint32_t por_ciento);

class Servidor {
 public:
  Servidor(cifrado::IdentidadServidor& identidad, Opciones opciones, Avisar avisar = {});
  ~Servidor();
  Servidor(const Servidor&) = delete;
  Servidor& operator=(const Servidor&) = delete;

  bool escuchar();
  std::uint16_t puerto() const { return puerto_; }
  bool falta_la_placa() const { return falta_la_placa_; }
  red::TipoDePlaca tipo_de_placa() const { return tipo_de_placa_; }
  bool base_abierta() const { return !canales_.empty(); }
  bool tiene_dueno() const;
  void codigo_para_reclamar(std::optional<cifrado::CodigoDueno> codigo) { opciones_.codigo_dueno = codigo; }
  const std::string& nombre() const { return nombre_; }
  bool pide_contrasena() const { return contrasena_.has_value(); }
  void clave_del_historial(cifrado::Secreto clave) { clave_historial_ = std::move(clave); }
  bool historial_cifrado() const { return historial_cifrado_; }
  void clave_del_segundo_paso(cifrado::Secreto clave) { clave_segundo_paso_ = std::move(clave); }
  void clave_de_archivos(cifrado::Secreto clave) { clave_archivos_ = std::move(clave); }
  void clave_de_invitaciones(cifrado::Secreto clave) { clave_invitaciones_ = std::move(clave); }
  const std::string& segundo_paso_quitado() const { return segundo_paso_quitado_; }
  const std::string& segundo_paso_permitido() const { return segundo_paso_permitido_; }
  const Seguridad& seguridad() const { return seguridad_; }
  bool maximo_en_xp() const { return opciones_.en_xp && seguridad_.nivel == Nivel::maximo; }

  void correr(const std::atomic<bool>& seguir);

 private:
  struct Conexion;
  struct Espera {
    int fallas = 0;
    std::chrono::steady_clock::time_point hasta{};
  };
  struct Registrado {
    UsuarioGuardado guardado;
    std::optional<SegundoPasoGuardado> segundo_paso;
    std::wstring comparable;
    std::chrono::steady_clock::time_point desde_reemplazos{};
    int reemplazos = 0;
    std::uint32_t generacion = 0;
    std::vector<LlaveGuardada> llaves;
    bool temporal = false;
  };
  enum class PrimerByte { esperar, tls, cerrar };

  void aceptar_nuevas(const red::Socket& escucha);
  void avanzar(Conexion& conexion);
  void atender(Conexion& conexion, const protocolo::Marco& marco);
  void atender_invitaciones(Conexion& conexion, const protocolo::Marco& marco);
  void atender_hola(Conexion& conexion, const protocolo::Marco& marco);
  void atender_presentacion(Conexion& conexion, const protocolo::Marco& marco);
  void atender_pedido(Conexion& conexion, const protocolo::Marco& marco);
  void entrar_a_canal(Conexion& conexion, const protocolo::Marco& marco);
  void silenciar(Conexion& conexion, const protocolo::Marco& marco);
  void silenciar_personas(Conexion& conexion, const protocolo::Marco& marco);
  void destinos_de_susurro(Conexion& conexion, const protocolo::Marco& marco);
  void enviar_chat(Conexion& conexion, const protocolo::Marco& marco);
  void pedir_historial(Conexion& conexion, const protocolo::Marco& marco);
  void crear_canal(Conexion& conexion, const protocolo::Marco& marco);
  void cambiar_canal(Conexion& conexion, const protocolo::Marco& marco);
  void mirar_canal(Conexion& conexion, const protocolo::Marco& marco);
  void borrar_canal(Conexion& conexion, const protocolo::Marco& marco);
  void nombrar_admin(Conexion& conexion, const protocolo::Marco& marco);
  void liberar_nombre(Conexion& conexion, const protocolo::Marco& marco);
  void segundo_paso(Conexion& conexion, const protocolo::Marco& marco);
  void quitar_segundo_paso(Conexion& conexion, const protocolo::Marco& marco);
  void permitir_segundo_paso(Conexion& conexion, const protocolo::Marco& marco);
  void pedir_config_seguridad(Conexion& conexion, const protocolo::Marco& marco);
  void cambiar_config_seguridad(Conexion& conexion, const protocolo::Marco& marco);
  void aplicar_seguridad(const Seguridad& nueva);
  void renovar(const std::vector<std::uint32_t>& ids);
  bool pide_segundo_paso(const UsuarioGuardado& usuario, bool reclama = false) const;
  bool comprobar_segundo_paso(Conexion& conexion, Registrado& yo, const protocolo::Presentarse& presentacion);
  void revisar_segundo_paso(Conexion& conexion);
  void revisar_y_difundir(Conexion& conexion);
  void difundir_rol(Conexion& conexion);
  void mostrar_sala(Conexion& conexion);
  void ofrecer_segundo_paso(Conexion& conexion);
  bool guardar_segundo_paso(const SegundoPasoGuardado& guardado);
  bool restringida(const Conexion& conexion) const;
  std::optional<protocolo::MotivoPresentacion> revisar_llave(Conexion& conexion,
                                                             const protocolo::Presentarse& presentacion,
                                                             gsl::span<const std::uint8_t> valor);
  void confirmar_llave(Conexion& conexion);
  void guardar_llaves(const Registrado& registrado);
  void pedir_avisos(const Conexion& conexion);
  void entregar_avisos(Conexion& conexion, const AvisosPendientes& pendientes);
  std::vector<Registrado>::iterator registrado_de(const ClaveDeUsuario& clave);
  std::uint32_t generacion_suelta(const ClaveDeUsuario& clave) const;
  void soltar_generacion(const Registrado& registrado);
  void avisar_a(const ClaveDeUsuario& clave, const protocolo::AvisoDeSeguridad& aviso);
  void cambiar_nombre_servidor(Conexion& conexion, const protocolo::Marco& marco);
  void cambiar_contrasena_servidor(Conexion& conexion, const protocolo::Marco& marco);
  void sacar_admin_guardado(Conexion& conexion, const protocolo::Marco& marco);
  void enviar_registro(Conexion& conexion);
  void guardar_hash(std::string hash, std::uint32_t quien, bool rehecha = false);
  std::vector<std::uint8_t> datos_publicos() const;
  void avisar_al_dueno(const protocolo::AvisoDeSeguridad& aviso);
  bool anotar(const protocolo::AvisoDeSeguridad& aviso, const std::optional<UsuarioGuardado>& usuario = std::nullopt);
  bool guardar_entrada(std::uint32_t id, const UsuarioGuardado& usuario, const Equipo& equipo, bool nueva);
  void rechazar_presentacion(Conexion& conexion, protocolo::MotivoPresentacion motivo, std::uint16_t espera = 0);
  void continuar_presentacion(Conexion& conexion, protocolo::Presentarse presentacion,
                               std::optional<cifrado::Secreto> contrasena);
  void comprobar_contrasena(Conexion& conexion, protocolo::Presentarse presentacion, cifrado::Secreto contrasena);
  void usar_invitacion(Conexion& conexion, protocolo::Presentarse presentacion, bool solo_sin_contrasena);
  void terminar_comprobaciones();
  std::uint16_t segundos_de_espera(IpDeTope ip, const ClaveDeUsuario& clave) const;
  std::uint16_t anotar_fallo(IpDeTope ip, const ClaveDeUsuario& clave);
  bool admitir_identidad(Conexion& conexion, const protocolo::Presentarse& presentacion,
                         std::vector<Registrado>::iterator& yo, bool reclama, bool& nueva);
  bool desalojar_una();
  bool guardar(const UsuarioGuardado& usuario);
  void anotar_salida(const ClaveDeUsuario& clave);
  void vencer_identidades();
  bool conectada(const ClaveDeUsuario& clave) const;
  void desplazar(Conexion& conexion);
  void error_de_protocolo(Conexion& conexion);
  void negar(Conexion& conexion, protocolo::TipoMensaje pedido, protocolo::MotivoNegado motivo);
  void cerrar_con_respuesta(Conexion& conexion);
  void difundir_chat(const protocolo::MensajeChat& mensaje);
  void avisar_novedades();
  void quitar_terminadas();
  void atender_udp(const red::Socket& udp);
  void renovar_claves();
  bool enviar_pendiente(Conexion& conexion);
  void revisar_lo_recibido(Conexion& conexion);
  void avisar(Evento evento, const Conexion& conexion);
  void avisar(Evento evento, const red::Direccion& origen);
  void falla(const red::Direccion& origen);
  Conexion* buscar_conectada(std::uint32_t id);
  void atender_pase(Conexion& conexion, const protocolo::Marco& marco);
  void entregar_archivos(Conexion& conexion);
  void pedir_pase(Conexion& conexion, const protocolo::Marco& marco);
  void cambiar_config_de_archivos(Conexion& conexion, const protocolo::Marco& marco);
  void pedir_config_de_archivos(Conexion& conexion, const protocolo::Marco& marco);
  void atender_pong(Conexion& conexion, const protocolo::Marco& marco);
  protocolo::PoliticaDeArchivos politica() const;
  protocolo::ConfigDeArchivosDelServidor config_de_archivos() const;
  ReglasDeArchivos reglas_de_archivos() const;
  PermisoDeArchivos permiso_de(const Conexion& conexion) const;
  void atender_archivos();
  void publicar_archivo(const ParaPublicar& listo);
  void avisar_bloqueo(const AvisoDeBloqueo& bloqueo);
  void sincronizar_archivos();
  void revisar_antivirus();
  void medir_freno();

  PrimerByte mirar_primer_byte(const red::Socket& socket, const red::Direccion& origen,
                               std::vector<std::uint8_t>& juntado);
  bool atender_control_udp(gsl::span<const std::uint8_t> datagrama, const red::Direccion& origen);
  void atender_red(Instante ahora);
  bool puede_conectarse(const red::Direccion& ip);
  bool sumar_conexion(red::Socket socket, const red::Direccion& origen, std::optional<protocolo::Pase32> por_relay);
  void atender_puente(Instante ahora);
  void sin_voz(std::uint32_t id);
  void pedir_codigos();
  protocolo::PedidoUpnp pedido_upnp(protocolo::AccionUpnp accion) const;
  void pedir_upnp();
  void atender_upnp(Instante ahora);
  void guardar_upnp(const protocolo::RespuestaUpnp& respuesta);
  DatosParaRedLocal datos_para_red_local() const;
  std::vector<red::Direccion> direcciones_de_relays() const;
  bool abrir_sockets();
  const red::Socket& udp_para(const red::Direccion& destino) const;
  void cambiar_config_de_red(Conexion& conexion, const protocolo::Marco& marco);
  void pedir_config_de_red(Conexion& conexion, const protocolo::Marco& marco);
  std::optional<std::uint32_t> permiso_para_configurar(Conexion& conexion, protocolo::TipoMensaje pedido);
  void avisar_config_de_red();
  void avisar_config_de_lista();
  void pedir_config_de_lista(Conexion& conexion, const protocolo::Marco& marco);
  void cambiar_config_de_lista(Conexion& conexion, const protocolo::Marco& marco);
  void atender_lista(Instante ahora);
  DatosParaLista datos_para_lista() const;
  void esperar_prueba_de_puerto(Conexion& conexion, const protocolo::Marco& marco);

  template <typename Mensaje>
  void encolar(Conexion& conexion, const Mensaje& mensaje);
  template <typename Mensaje>
  void difundir(const Mensaje& mensaje, std::uint32_t excepto = 0);
  void encolar_bytes(Conexion& conexion, const std::vector<std::uint8_t>& marco);

  cifrado::IdentidadServidor& identidad_;
  Opciones opciones_;
  Avisar avisar_;
  std::array<std::unique_ptr<cifrado::ConfigTls>, 3> configs_;
  std::vector<std::uint8_t> marco_cadena_;
  VersionPrograma programa_minimo_fijo_;
  red::Socket escucha_;
  red::Socket udp_;
  red::Socket escucha_otra_;
  red::Socket udp_otra_;
  red::Despertador despertador_;
  std::unique_ptr<Voz> voz_;
  std::uint16_t puerto_ = 0;
  red::Familia familia_principal_ = red::Familia::ipv4;
  bool falta_la_placa_ = false;
  red::TipoDePlaca tipo_de_placa_ = red::TipoDePlaca::comun;
  std::vector<std::unique_ptr<Conexion>> conexiones_;
  std::chrono::steady_clock::time_point aceptar_desde_{};
  std::chrono::steady_clock::time_point revisar_voz_en_{};
  Proteccion proteccion_;
  std::vector<Canal> canales_;
  std::size_t canales_pedidos_ = 0;
  Retencion retencion_ = Retencion::siempre;
  std::uint32_t proximo_id_ = 1;
  std::vector<Registrado> registrados_;
  std::map<ClaveDeUsuario, std::uint32_t> generaciones_sueltas_;
  std::map<IpDeTope, std::pair<std::chrono::steady_clock::time_point, int>> nuevas_por_ip_;
  std::pair<std::chrono::steady_clock::time_point, int> nuevas_en_total_{};
  std::chrono::steady_clock::time_point proxima_limpieza_{};
  std::optional<ContrasenaGuardada> contrasena_;
  cifrado::Secreto clave_historial_;
  bool historial_cifrado_ = false;
  cifrado::Secreto clave_segundo_paso_;
  std::string segundo_paso_quitado_;
  std::string segundo_paso_permitido_;
  Seguridad seguridad_;
  bool rehacer_contrasena_ = false;
  std::uint64_t version_contrasena_ = 0;
  std::uint64_t version_config_ = 0;
  std::uint64_t proxima_marca_ = 0;
  std::map<IpDeTope, Espera> esperas_por_ip_;
  std::map<ClaveDeUsuario, Espera> esperas_por_clave_;
  std::string nombre_;
  std::uint64_t proximo_mensaje_sin_guardar_ = 1;
  Comprobador comprobador_;
  ServicioBase base_;
  cifrado::Secreto clave_archivos_;
  protocolo::ConfigDeArchivos config_archivos_;
  std::vector<Canal> canales_enviados_;
  std::chrono::steady_clock::time_point proximo_freno_{};
  bool freno_activo_ = false;
  protocolo::EstadoAntivirus estado_enviado_ = protocolo::EstadoAntivirus::apagado;
  std::uint64_t fecha_enviada_ = 0;
  bool vieja_enviada_ = false;
  std::unique_ptr<Archivos> archivos_;
  protocolo::ConfigDeRed config_red_;
  cifrado::Secreto clave_invitaciones_;
  std::chrono::steady_clock::time_point codigos_desde_{};
  std::uint32_t codigos_malos_ = 0;
  AnuncioEnRedLocal red_local_;
  PruebaDePuerto prueba_;
  PuenteRelay puente_;
  std::unique_ptr<TrabajoUpnp> upnp_;
  std::vector<ReenvioUpnp> reenvios_upnp_;
  protocolo::EstadoUpnp estado_upnp_ = protocolo::EstadoUpnp::apagado;
  std::optional<red::Direccion> ip_del_modem_;
  Instante renovar_upnp_ = Instante::max();
  protocolo::ConfigDeLista config_lista_;
  AnotacionesEnDirectorios anotaciones_;
  RespuestaAlDirectorio respuesta_directorio_;
  TopePorIp tope_ping_ = tope_de_ping_publico();
  FichaArmada ficha_;
  std::optional<cifrado::Huella::Bytes> anotado_en_lista_;
  Instante revisar_lista_{};
  NodoDelServidor nodo_{identidad_.huella().bytes(), opciones_.nodo};
};

}
