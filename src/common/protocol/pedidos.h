#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/cadena.h"
#include "common/cifrado/llave.h"
#include "common/cifrado/secreto.h"
#include "common/niveles.h"
#include "common/protocol/bytes.h"
#include "common/protocol/caminos.h"
#include "common/protocol/marcos.h"
#include "common/protocol/mensajes.h"

namespace ventrik::protocolo {
constexpr std::size_t kMaximoCanalesEnLista = 256;
constexpr std::size_t kMaximoUsuariosEnLista = 1024;
constexpr std::size_t kMaximoMensajesEnHistorial = 256;
constexpr std::size_t kMaximoOpus = 400;
constexpr std::size_t kMaximoDatagrama = 2048;
constexpr std::size_t kMaximoCuerpoPresentacion = 1024;
constexpr std::size_t kBytesClavePublica = 65;
constexpr std::size_t kBytesDatosDeLlave = 37;
constexpr std::size_t kBytesDesafioDeLlave = 32;
constexpr std::size_t kBytesEquipo = 32;
constexpr std::size_t kMaximoFirma = 72;
constexpr std::size_t kBytesValorDeConexion = 32;
constexpr std::size_t kMaximoBytesContrasena = 127;
constexpr std::uint32_t kCanalGeneral = 1;
constexpr std::size_t kMaximoCanales = 60;
constexpr std::uint8_t kSilencioMicrofono = 1;
constexpr std::uint8_t kSilencioAudio = 2;
constexpr std::size_t kMaximoSilenciados = 32;
constexpr std::size_t kLugaresDeSusurro = 4;
constexpr std::size_t kMaximoPersonasEnSusurro = 8;
constexpr std::size_t kMaximoCuerpoCadena =
    1 + cifrado::kMaximoEslabones * (2 * cifrado::kBytesClavePublica + 4 + 1 + cifrado::kMaximoFirma);
constexpr std::size_t kBytesSecretoSegundoPaso = 20;
constexpr std::uint32_t kTopeCodigoSegundoPaso = 1000000;
constexpr std::uint32_t kSinCodigo = 0xFFFFFFFFu;
constexpr std::size_t kBytesIdArchivo = 16;
constexpr std::size_t kBytesHuellaArchivo = 32;
constexpr std::size_t kBytesPase = 32;
constexpr std::size_t kBytesNumeroDeSubida = 16;
constexpr std::size_t kMaximoBytesNombreArchivo = 512;
constexpr std::size_t kMaximoBytesCarpeta = 1024;
constexpr std::size_t kMaximoBytesVersionAntivirus = 32;
constexpr std::uint64_t kMaximoTamanoArchivo = 2147483647ull;
constexpr std::uint64_t kMiB = 1024ull * 1024;
constexpr std::array<std::uint64_t, 5> kTamanosMaximos = {25 * kMiB, 100 * kMiB, 500 * kMiB, 1024 * kMiB,
                                                          kMaximoTamanoArchivo};
constexpr std::uint8_t kTamanoDeFabrica = 2;
constexpr std::array<std::uint32_t, 6> kVelocidades = {0, 256 * 1024, 512 * 1024, 1024 * 1024, 2048 * 1024,
                                                       5120 * 1024};
constexpr std::uint8_t kRetencionesElegibles = 3;
constexpr std::uint8_t kRetencionesConNoGuardar = 4;
constexpr std::size_t kMaximoInvitaciones = 100;
constexpr std::array<std::uint32_t, 7> kVencimientosDeInvitacion = {1800, 3600, 21600, 43200, 86400, 604800, 0};
constexpr std::array<std::uint16_t, 7> kUsosDeInvitacion = {0, 1, 5, 10, 25, 50, 100};

using IdArchivo = std::array<std::uint8_t, kBytesIdArchivo>;
using HuellaArchivo = std::array<std::uint8_t, kBytesHuellaArchivo>;
using Pase32 = std::array<std::uint8_t, kBytesPase>;
using NumeroDeSubida = std::array<std::uint8_t, kBytesNumeroDeSubida>;

enum class TipoArchivo : std::uint8_t { otro = 0, imagen, audio, video, texto, documento, comprimido, programa };
constexpr TipoArchivo kUltimoTipoArchivo = TipoArchivo::programa;

enum class EstadoArchivo : std::uint8_t {
  subiendo = 1,
  analizando,
  analizado,
  sin_analizar,
  con_contrasena,
  bloqueado,
  bloqueado_por_windows,
  no_se_pudo_analizar,
  ya_no_esta,
  por_borrar
};
constexpr EstadoArchivo kUltimoEstadoArchivo = EstadoArchivo::por_borrar;

constexpr bool esta_publicado(EstadoArchivo estado) {
  return estado == EstadoArchivo::analizado || estado == EstadoArchivo::sin_analizar ||
         estado == EstadoArchivo::con_contrasena;
}

constexpr EstadoArchivo marca_para_mostrar(std::uint8_t marca) {
  return marca >= static_cast<std::uint8_t>(EstadoArchivo::subiendo) &&
                 marca <= static_cast<std::uint8_t>(kUltimoEstadoArchivo)
             ? static_cast<EstadoArchivo>(marca)
             : EstadoArchivo::sin_analizar;
}

struct Adjunto {
  IdArchivo id{};
  std::string nombre;
  std::uint64_t tamano = 0;
  HuellaArchivo huella{};
  TipoArchivo tipo = TipoArchivo::otro;
  std::uint8_t marca = static_cast<std::uint8_t>(EstadoArchivo::sin_analizar);
};

bool operator==(const Adjunto& a, const Adjunto& b);

bool es_nombre_de_adjunto_valido(std::string_view nombre);
bool es_tamano_de_archivo_valido(std::uint64_t tamano);

std::size_t bytes_de(const Adjunto& adjunto);

void escribir_adjunto(Escritor& escritor, const std::optional<Adjunto>& adjunto);
void leer_adjunto(Lector& lector, std::optional<Adjunto>& adjunto);

enum class SiNoSePuedeAnalizar : std::uint8_t { no_publicar = 0, publicar_sin_analizar = 1 };

struct ConfigDeArchivos {
  std::uint8_t tamano = kTamanoDeFabrica;
  std::uint8_t retencion = 0;
  SiNoSePuedeAnalizar si_no_se_puede = SiNoSePuedeAnalizar::no_publicar;
  std::uint8_t velocidad = 0;
};

bool operator==(const ConfigDeArchivos& a, const ConfigDeArchivos& b);

bool es_valida(const ConfigDeArchivos& config);

void escribir_config_de_archivos(Escritor& escritor, const ConfigDeArchivos& config);
void leer_config_de_archivos(Lector& lector, ConfigDeArchivos& config);

enum class EstadoAntivirus : std::uint8_t {
  apagado = 0,
  listo,
  falta,
  huella_distinta,
  sin_base,
  base_vieja,
  base_vencida,
  sin_memoria,
  sin_caja,
  sin_base_en_xp
};
constexpr EstadoAntivirus kUltimoEstadoAntivirus = EstadoAntivirus::sin_base_en_xp;

constexpr bool es_silencio_valido(std::uint8_t silencio) {
  return silencio == 0 || silencio == kSilencioMicrofono || silencio == (kSilencioMicrofono | kSilencioAudio);
}

struct EntradaConLlave {
  cifrado::LlavePublica llave;
  std::vector<std::uint8_t> permiso;
  std::array<std::uint8_t, kBytesDatosDeLlave> datos{};
  std::vector<std::uint8_t> firma;
};

struct Presentarse {
  static constexpr TipoMensaje kTipo = TipoMensaje::presentarse;
  std::string nombre;
  std::optional<std::array<std::uint8_t, 16>> codigo_dueno;
  std::array<std::uint8_t, kBytesClavePublica> clave{};
  std::array<std::uint8_t, kBytesEquipo> equipo{};
  std::string contrasena;
  std::optional<std::uint32_t> segundo_paso;
  std::uint32_t generacion = 0;
  std::vector<std::uint8_t> firma;
  std::optional<EntradaConLlave> llave;
};

std::vector<std::uint8_t> lo_que_se_firma(const Presentarse& mensaje, std::uint16_t protocolo,
                                          gsl::span<const std::uint8_t> huella,
                                          gsl::span<const std::uint8_t> valor_de_conexion);

std::optional<std::array<std::uint8_t, kBytesDesafioDeLlave>> desafio_de_llave(
    const Presentarse& mensaje, std::uint16_t protocolo, gsl::span<const std::uint8_t> huella,
    gsl::span<const std::uint8_t> valor_de_llave);

bool es_pedido(std::uint16_t tipo);

enum class TipoCanal : std::uint8_t { voz = 1, texto = 2 };

bool es_tipo_valido(TipoCanal tipo, bool solo_admins);

struct CanalInfo {
  std::uint32_t id = 0;
  std::string nombre;
  TipoCanal tipo = TipoCanal::voz;
  bool solo_admins = false;
  std::uint32_t contador = 0;
};

enum class Rol : std::uint8_t { ninguno = 0, admin = 1, dueno = 2 };

struct UsuarioInfo {
  std::uint32_t id = 0;
  std::string nombre;
  std::uint32_t canal = 0;
  std::uint8_t silencio = 0;
  Rol rol = Rol::ninguno;
};

struct Presentado {
  static constexpr TipoMensaje kTipo = TipoMensaje::presentado;
  std::uint32_t tu_id = 0;
  Rol rol = Rol::ninguno;
  std::string servidor;
  std::vector<CanalInfo> canales;
  std::vector<UsuarioInfo> usuarios;
};

enum class MotivoPresentacion : std::uint8_t {
  nombre_invalido = 1,
  nombre_en_uso = 2,
  codigo_incorrecto = 3,
  lleno = 4,
  firma_invalida = 5,
  demasiadas = 6,
  falta_contrasena = 7,
  contrasena_incorrecta = 8,
  ocupado = 9,
  esperar = 10,
  falta_segundo_paso = 11,
  segundo_paso_incorrecto = 12,
  segundo_paso_bloqueado = 13,
  llave_anulada = 14,
  llave_clonada = 15,
  codigo_usado = 16,
  invitacion_invalida = 17,
  invitacion_vencida = 18,
  invitacion_gastada = 19,
  solo_con_invitacion = 20,
};
constexpr MotivoPresentacion kUltimoMotivoPresentacion = MotivoPresentacion::solo_con_invitacion;

struct PresentacionRechazada {
  static constexpr TipoMensaje kTipo = TipoMensaje::presentacion_rechazada;
  MotivoPresentacion motivo = MotivoPresentacion::nombre_invalido;
  std::uint16_t espera = 0;
};

struct UsuarioEntro {
  static constexpr TipoMensaje kTipo = TipoMensaje::usuario_entro;
  UsuarioInfo usuario;
};

struct UsuarioSalio {
  static constexpr TipoMensaje kTipo = TipoMensaje::usuario_salio;
  std::uint32_t id = 0;
};

struct UsuarioCambioCanal {
  static constexpr TipoMensaje kTipo = TipoMensaje::usuario_cambio_canal;
  std::uint32_t id = 0;
  std::uint32_t canal = 0;
};

struct CanalCreado {
  static constexpr TipoMensaje kTipo = TipoMensaje::canal_creado;
  CanalInfo canal;
};

struct CanalCambiado {
  static constexpr TipoMensaje kTipo = TipoMensaje::canal_cambiado;
  CanalInfo canal;
};

struct CanalBorrado {
  static constexpr TipoMensaje kTipo = TipoMensaje::canal_borrado;
  std::uint32_t id = 0;
  std::uint32_t movidos_a = 0;
};

struct EntrarACanal {
  static constexpr TipoMensaje kTipo = TipoMensaje::entrar_a_canal;
  std::uint32_t canal = 0;
};

struct Silenciar {
  static constexpr TipoMensaje kTipo = TipoMensaje::silenciar;
  std::uint8_t silencio = 0;
};

struct SilenciarPersonas {
  static constexpr TipoMensaje kTipo = TipoMensaje::silenciar_personas;
  std::vector<std::uint32_t> usuarios;
};

struct DestinosDeSusurro {
  static constexpr TipoMensaje kTipo = TipoMensaje::destinos_de_susurro;
  std::uint8_t lugar = 1;
  std::uint32_t canal = 0;
  std::vector<std::uint32_t> personas;
};

struct UsuarioSilencio {
  static constexpr TipoMensaje kTipo = TipoMensaje::usuario_silencio;
  std::uint32_t id = 0;
  std::uint8_t silencio = 0;
};

struct EnviarChat {
  static constexpr TipoMensaje kTipo = TipoMensaje::enviar_chat;
  std::uint32_t canal = 0;
  std::string texto;
};

struct MensajeChat {
  static constexpr TipoMensaje kTipo = TipoMensaje::mensaje_chat;
  std::uint64_t id = 0;
  std::uint32_t canal = 0;
  std::uint32_t numero = 0;
  std::uint32_t autor_id = 0;
  std::string autor;
  std::uint64_t hora_ms = 0;
  std::string texto;
  std::optional<Adjunto> adjunto;
};

enum class Sentido : std::uint8_t { viejos = 1, nuevos = 2 };

struct PedirHistorial {
  static constexpr TipoMensaje kTipo = TipoMensaje::pedir_historial;
  std::uint32_t canal = 0;
  std::uint64_t desde = 0;
  Sentido sentido = Sentido::viejos;
  std::uint16_t cantidad = static_cast<std::uint16_t>(kMaximoMensajesEnHistorial);
};

struct MensajeGuardado {
  std::uint64_t id = 0;
  std::uint32_t numero = 0;
  std::string autor;
  std::uint64_t hora_ms = 0;
  std::string texto;
  std::optional<Adjunto> adjunto;
};

struct Historial {
  static constexpr TipoMensaje kTipo = TipoMensaje::historial;
  std::uint32_t canal = 0;
  std::uint64_t desde = 0;
  Sentido sentido = Sentido::viejos;
  bool hay_mas = false;
  std::vector<MensajeGuardado> mensajes;
};

struct CrearCanal {
  static constexpr TipoMensaje kTipo = TipoMensaje::crear_canal;
  std::string nombre;
  TipoCanal tipo = TipoCanal::voz;
  bool solo_admins = false;
};

struct CambiarCanal {
  static constexpr TipoMensaje kTipo = TipoMensaje::cambiar_canal;
  std::uint32_t canal = 0;
  std::string nombre;
  bool solo_admins = false;
};

struct MirarCanal {
  static constexpr TipoMensaje kTipo = TipoMensaje::mirar_canal;
  std::uint32_t canal = 0;
};

struct Contador {
  std::uint32_t canal = 0;
  std::uint32_t contador = 0;
};

struct MensajesNuevos {
  static constexpr TipoMensaje kTipo = TipoMensaje::mensajes_nuevos;
  std::vector<Contador> canales;
};

struct BorrarCanal {
  static constexpr TipoMensaje kTipo = TipoMensaje::borrar_canal;
  std::uint32_t canal = 0;
};

enum class MotivoNegado : std::uint8_t {
  sin_permiso = 1,
  no_existe = 2,
  texto_invalido = 3,
  demasiado_rapido = 4,
  lleno = 5,
  nombre_en_uso = 6,
  tipo_de_canal = 7,
  nombre_libre = 8,
  codigo_incorrecto = 9,
  falta_segundo_paso = 10,
  demasiado_grande = 11,
  sin_espacio = 12,
  cuota = 13,
  demasiados_a_la_vez = 14,
  tipo_no_aceptado = 15,
  comprimidos_rechazados = 16,
  cuarentena_llena = 17,
  subidas_bloqueadas = 18,
  huella_distinta = 19,
  ya_no_esta = 20,
  demasiado_lento = 21,
  invitacion_invalida = 22,
  invitacion_vencida = 23,
  invitacion_gastada = 24,
  solo_con_invitacion = 25,
  demasiadas_invitaciones = 26,
  relay_lleno = 27,
};
constexpr MotivoNegado kUltimoMotivoNegado = MotivoNegado::relay_lleno;

struct Negado {
  static constexpr TipoMensaje kTipo = TipoMensaje::negado;
  TipoMensaje pedido = TipoMensaje::presentarse;
  MotivoNegado motivo = MotivoNegado::sin_permiso;
};

struct Desplazado {
  static constexpr TipoMensaje kTipo = TipoMensaje::desplazado;
};

struct NombrarAdmin {
  static constexpr TipoMensaje kTipo = TipoMensaje::nombrar_admin;
  std::uint32_t usuario = 0;
  bool admin = false;
};

struct UsuarioRol {
  static constexpr TipoMensaje kTipo = TipoMensaje::usuario_rol;
  std::uint32_t id = 0;
  Rol rol = Rol::ninguno;
};

struct LiberarNombre {
  static constexpr TipoMensaje kTipo = TipoMensaje::liberar_nombre;
  std::string nombre;
};

enum class Seguridad : std::uint8_t {
  entrada_nueva = 1,
  equipo_nuevo = 2,
  admin_nombrado = 3,
  admin_quitado = 4,
  canal_borrado = 5,
  nombre_liberado = 6,
  ip_bloqueada = 7,
  segundo_paso_configurado = 8,
  segundo_paso_quitado = 9,
  config_cambiada = 10,
  segundo_paso_bloqueado = 11,
  llave_nueva = 12,
  posible_llave_clonada = 13,
  archivo_bloqueado = 14,
  invitacion_creada = 15,
  invitacion_anulada = 16,
  codigos_invalidos = 17,
};

constexpr Seguridad kUltimaSeguridad = Seguridad::codigos_invalidos;

struct SegundoPaso {
  static constexpr TipoMensaje kTipo = TipoMensaje::segundo_paso;
  std::uint32_t codigo = 0;
};

struct PermitirSegundoPaso {
  static constexpr TipoMensaje kTipo = TipoMensaje::permitir_segundo_paso;
  std::uint32_t usuario = 0;
};

enum class FaltaSegundoPaso : std::uint8_t { nada = 0, activar = 1, pedir_permiso = 2, volver_a_entrar = 3 };

struct EstadoSegundoPaso {
  static constexpr TipoMensaje kTipo = TipoMensaje::estado_segundo_paso;
  FaltaSegundoPaso falta = FaltaSegundoPaso::nada;
  bool todos = false;
};

struct QuitarSegundoPaso {
  static constexpr TipoMensaje kTipo = TipoMensaje::quitar_segundo_paso;
  std::string nombre;
};

struct ConfigurarSegundoPaso {
  static constexpr TipoMensaje kTipo = TipoMensaje::configurar_segundo_paso;
  ~ConfigurarSegundoPaso() { cifrado::borrar(secreto); }
  std::array<std::uint8_t, kBytesSecretoSegundoPaso> secreto{};
};

struct PedirConfigSeguridad {
  static constexpr TipoMensaje kTipo = TipoMensaje::pedir_config_seguridad;
};

struct CambiarConfigSeguridad {
  static constexpr TipoMensaje kTipo = TipoMensaje::cambiar_config_seguridad;
  ventrik::Seguridad seguridad;
};

struct ConfigSeguridad {
  static constexpr TipoMensaje kTipo = TipoMensaje::config_seguridad;
  ventrik::Seguridad seguridad;
  bool xp = false;
};

struct AvisoDeSeguridad {
  static constexpr TipoMensaje kTipo = TipoMensaje::aviso_de_seguridad;
  Seguridad tipo = Seguridad::entrada_nueva;
  std::uint64_t hora_ms = 0;
  std::string quien;
  std::string detalle;
};

struct CadenaDeClaves {
  static constexpr TipoMensaje kTipo = TipoMensaje::cadena_de_claves;
  cifrado::Cadena cadena;
};

constexpr std::size_t kMaximoFilasDelRegistro = 100;
constexpr std::size_t kMaximoAdminsEnRegistro = 100;

struct CambiarNombreServidor {
  static constexpr TipoMensaje kTipo = TipoMensaje::cambiar_nombre_servidor;
  std::string nombre;
};

struct CambiarContrasenaServidor {
  static constexpr TipoMensaje kTipo = TipoMensaje::cambiar_contrasena_servidor;
  std::string contrasena;
};

struct PedirRegistro {
  static constexpr TipoMensaje kTipo = TipoMensaje::pedir_registro;
};

struct SacarAdminGuardado {
  static constexpr TipoMensaje kTipo = TipoMensaje::sacar_admin_guardado;
  std::string nombre;
};

struct NombreServidor {
  static constexpr TipoMensaje kTipo = TipoMensaje::nombre_servidor;
  std::string nombre;
};

struct AdminGuardado {
  std::string nombre;
  std::array<std::uint8_t, kBytesClavePublica> clave{};
};

struct RegistroDeSeguridad {
  static constexpr TipoMensaje kTipo = TipoMensaje::registro_de_seguridad;
  bool con_contrasena = false;
  std::vector<AdminGuardado> admins;
  std::vector<AvisoDeSeguridad> entradas;
};

struct Ping {
  static constexpr TipoMensaje kTipo = TipoMensaje::ping;
  std::uint64_t marca = 0;
};

struct Pong {
  static constexpr TipoMensaje kTipo = TipoMensaje::pong;
  std::uint64_t marca = 0;
};

struct ClaveVoz {
  static constexpr TipoMensaje kTipo = TipoMensaje::clave_voz;
  std::array<std::uint8_t, 16> identidad{};
  bool voz_fija = false;
  std::uint64_t numero = 0;
};

struct PedirPase {
  static constexpr TipoMensaje kTipo = TipoMensaje::pedir_pase;
};

struct Pase {
  static constexpr TipoMensaje kTipo = TipoMensaje::pase;
  ~Pase() { cifrado::borrar(pase); }
  Pase32 pase{};
};

struct PoliticaDeArchivos {
  static constexpr TipoMensaje kTipo = TipoMensaje::politica_de_archivos;
  std::uint64_t tamano_maximo = 0;
  bool antivirus = false;
  SiNoSePuedeAnalizar si_no_se_puede = SiNoSePuedeAnalizar::no_publicar;
  bool rechaza_comprimidos = false;
  bool comparte_base = false;
  std::uint8_t retencion = 0;
};

struct PedirConfigDeArchivos {
  static constexpr TipoMensaje kTipo = TipoMensaje::pedir_config_de_archivos;
};

struct CambiarConfigDeArchivos {
  static constexpr TipoMensaje kTipo = TipoMensaje::cambiar_config_de_archivos;
  ConfigDeArchivos config;
};

struct ConfigDeArchivosDelServidor {
  static constexpr TipoMensaje kTipo = TipoMensaje::config_de_archivos;
  ConfigDeArchivos config;
  std::string carpeta;
  EstadoAntivirus antivirus = EstadoAntivirus::apagado;
  std::string version_antivirus;
  std::uint64_t fecha_base_ms = 0;
  bool freshclam_avisa_vieja = false;
};

struct EstadoDeArchivo {
  static constexpr TipoMensaje kTipo = TipoMensaje::estado_de_archivo;
  IdArchivo archivo{};
  std::uint32_t canal = 0;
  std::uint8_t estado = static_cast<std::uint8_t>(EstadoArchivo::analizando);
};

enum class ClaseDeInvitacion : std::uint8_t { enlace = 1, codigo_corto = 2 };

struct OpcionesDeInvitacion {
  std::uint8_t vence = 5;
  std::uint8_t usos = 0;
  bool sin_contrasena = false;
  bool temporal = false;
  bool un_solo_uso = false;
};

bool es_opciones_de_invitacion_validas(const OpcionesDeInvitacion& opciones);
void escribir_opciones_de_invitacion(Escritor& escritor, const OpcionesDeInvitacion& opciones);
void leer_opciones_de_invitacion(Lector& lector, OpcionesDeInvitacion& opciones);
void escribir_letras_de_codigo(Escritor& escritor, const CodigoCorto& codigo);
void leer_letras_de_codigo(Lector& lector, CodigoCorto& codigo);

struct UsarInvitacion {
  static constexpr TipoMensaje kTipo = TipoMensaje::usar_invitacion;
  ~UsarInvitacion() {
    cifrado::borrar(secreto);
    cifrado::borrar(codigo);
  }
  ClaseDeInvitacion clase = ClaseDeInvitacion::enlace;
  SecretoInvitacion secreto{};
  CodigoCorto codigo{};
};

struct CrearInvitacion {
  static constexpr TipoMensaje kTipo = TipoMensaje::crear_invitacion;
  OpcionesDeInvitacion opciones;
};

struct PedirInvitaciones {
  static constexpr TipoMensaje kTipo = TipoMensaje::pedir_invitaciones;
};

struct AnularInvitacion {
  static constexpr TipoMensaje kTipo = TipoMensaje::anular_invitacion;
  std::uint32_t id = 0;
};

struct InvitacionCreada {
  static constexpr TipoMensaje kTipo = TipoMensaje::invitacion_creada;
  ~InvitacionCreada() {
    cifrado::borrar(secreto);
    cifrado::borrar(codigo);
  }
  std::uint32_t id = 0;
  SecretoInvitacion secreto{};
  CodigoCorto codigo{};
  std::uint64_t vence_ms = 0;
  Caminos caminos;
};

struct InvitacionInfo {
  std::uint32_t id = 0;
  std::string creador;
  std::string usada_por;
  std::uint64_t creada_ms = 0;
  std::uint64_t vence_ms = 0;
  std::uint16_t usos_maximos = 0;
  std::uint16_t usos = 0;
  bool sin_contrasena = false;
  bool temporal = false;
  bool un_solo_uso = false;
  bool anulada = false;
};

struct ListaDeInvitaciones {
  static constexpr TipoMensaje kTipo = TipoMensaje::lista_de_invitaciones;
  std::vector<InvitacionInfo> lista;
};

enum class EstadoUpnp : std::uint8_t { apagado = 0, abriendo = 1, abierto = 2, sin_modem = 3, ocupado_por_otro = 4, fallo = 5 };
constexpr EstadoUpnp kUltimoEstadoUpnp = EstadoUpnp::fallo;
enum class EstadoRelay : std::uint8_t { apagado = 0, conectando = 1, anotado = 2, lleno = 3, sin_respuesta = 4, rechazado = 5 };
constexpr EstadoRelay kUltimoEstadoRelay = EstadoRelay::rechazado;

struct EstadoDeRed {
  EstadoUpnp upnp = EstadoUpnp::apagado;
  EstadoRelay relay = EstadoRelay::apagado;
  std::optional<red::Direccion> ip_del_relay;
  std::optional<red::Direccion> ip_del_modem;
};

struct PedirConfigDeRed {
  static constexpr TipoMensaje kTipo = TipoMensaje::pedir_config_de_red;
};

struct CambiarConfigDeRed {
  static constexpr TipoMensaje kTipo = TipoMensaje::cambiar_config_de_red;
  ConfigDeRed config;
};

struct ConfigDeRedDelServidor {
  static constexpr TipoMensaje kTipo = TipoMensaje::config_de_red;
  ConfigDeRed config;
  EstadoDeRed estado;
};

struct EsperarPruebaDePuerto {
  static constexpr TipoMensaje kTipo = TipoMensaje::esperar_prueba_de_puerto;
  ~EsperarPruebaDePuerto() { cifrado::borrar(numero); }
  NumeroDePrueba numero{};
  std::optional<red::Direccion> origen;
};

enum class TipoFlujo : std::uint8_t { voz = 1 };

constexpr std::uint8_t kNivelMaximo = 127;

struct Medio {
  TipoFlujo tipo = TipoFlujo::voz;
  std::uint8_t flujo = 0;
  std::uint16_t numero = 0;
  std::vector<std::uint8_t> datos;
  std::uint16_t tiempo = 0;
  std::uint8_t nivel = 0;
};

struct MedioSubida {
  static constexpr TipoMensaje kTipo = TipoMensaje::medio_subida;
  Medio medio;
};

struct MedioBajada {
  static constexpr TipoMensaje kTipo = TipoMensaje::medio_bajada;
  std::uint32_t origen = 0;
  Medio medio;
};

#define VENTRIK_MENSAJE(Tipo)                     \
  void escribir(Escritor& escritor, const Tipo& mensaje); \
  void leer(Lector& lector, Tipo& mensaje);

VENTRIK_MENSAJE(Presentarse)
VENTRIK_MENSAJE(Presentado)
VENTRIK_MENSAJE(PresentacionRechazada)
VENTRIK_MENSAJE(UsuarioEntro)
VENTRIK_MENSAJE(UsuarioSalio)
VENTRIK_MENSAJE(UsuarioCambioCanal)
VENTRIK_MENSAJE(CanalCreado)
VENTRIK_MENSAJE(CanalCambiado)
VENTRIK_MENSAJE(CanalBorrado)
VENTRIK_MENSAJE(EntrarACanal)
VENTRIK_MENSAJE(Silenciar)
VENTRIK_MENSAJE(SilenciarPersonas)
VENTRIK_MENSAJE(DestinosDeSusurro)
VENTRIK_MENSAJE(UsuarioSilencio)
VENTRIK_MENSAJE(EnviarChat)
VENTRIK_MENSAJE(MensajeChat)
VENTRIK_MENSAJE(PedirHistorial)
VENTRIK_MENSAJE(Historial)
VENTRIK_MENSAJE(CrearCanal)
VENTRIK_MENSAJE(CambiarCanal)
VENTRIK_MENSAJE(MirarCanal)
VENTRIK_MENSAJE(MensajesNuevos)
VENTRIK_MENSAJE(BorrarCanal)
VENTRIK_MENSAJE(Negado)
VENTRIK_MENSAJE(Desplazado)
VENTRIK_MENSAJE(NombrarAdmin)
VENTRIK_MENSAJE(UsuarioRol)
VENTRIK_MENSAJE(LiberarNombre)
VENTRIK_MENSAJE(AvisoDeSeguridad)
VENTRIK_MENSAJE(CadenaDeClaves)
VENTRIK_MENSAJE(SegundoPaso)
VENTRIK_MENSAJE(PermitirSegundoPaso)
VENTRIK_MENSAJE(EstadoSegundoPaso)
VENTRIK_MENSAJE(QuitarSegundoPaso)
VENTRIK_MENSAJE(ConfigurarSegundoPaso)
VENTRIK_MENSAJE(PedirConfigSeguridad)
VENTRIK_MENSAJE(CambiarConfigSeguridad)
VENTRIK_MENSAJE(ConfigSeguridad)
VENTRIK_MENSAJE(CambiarNombreServidor)
VENTRIK_MENSAJE(CambiarContrasenaServidor)
VENTRIK_MENSAJE(PedirRegistro)
VENTRIK_MENSAJE(SacarAdminGuardado)
VENTRIK_MENSAJE(NombreServidor)
VENTRIK_MENSAJE(RegistroDeSeguridad)
VENTRIK_MENSAJE(Ping)
VENTRIK_MENSAJE(Pong)
VENTRIK_MENSAJE(ClaveVoz)
VENTRIK_MENSAJE(MedioSubida)
VENTRIK_MENSAJE(MedioBajada)
VENTRIK_MENSAJE(PedirPase)
VENTRIK_MENSAJE(Pase)
VENTRIK_MENSAJE(PoliticaDeArchivos)
VENTRIK_MENSAJE(PedirConfigDeArchivos)
VENTRIK_MENSAJE(CambiarConfigDeArchivos)
VENTRIK_MENSAJE(ConfigDeArchivosDelServidor)
VENTRIK_MENSAJE(EstadoDeArchivo)
VENTRIK_MENSAJE(UsarInvitacion)
VENTRIK_MENSAJE(CrearInvitacion)
VENTRIK_MENSAJE(PedirInvitaciones)
VENTRIK_MENSAJE(AnularInvitacion)
VENTRIK_MENSAJE(InvitacionCreada)
VENTRIK_MENSAJE(ListaDeInvitaciones)
VENTRIK_MENSAJE(PedirConfigDeRed)
VENTRIK_MENSAJE(CambiarConfigDeRed)
VENTRIK_MENSAJE(ConfigDeRedDelServidor)
VENTRIK_MENSAJE(EsperarPruebaDePuerto)

#undef VENTRIK_MENSAJE

template <typename Mensaje>
std::optional<Mensaje> leer_mensaje(gsl::span<const std::uint8_t> cuerpo) {
  Lector lector(cuerpo);
  Mensaje mensaje{};
  leer(lector, mensaje);
  if (!lector.terminado()) {
    return std::nullopt;
  }
  return mensaje;
}

template <typename Mensaje>
[[nodiscard]] bool armar_mensaje(const Mensaje& mensaje, std::vector<std::uint8_t>& salida) {
  Escritor escritor;
  escribir(escritor, mensaje);
  return escritor.ok() &&
         armar_marco(static_cast<std::uint16_t>(Mensaje::kTipo), escritor.datos(), salida);
}

template <typename Mensaje>
[[nodiscard]] bool armar_datagrama(const Mensaje& mensaje, std::vector<std::uint8_t>& salida) {
  Escritor escritor(std::move(salida));
  escritor.escribir_u16(static_cast<std::uint16_t>(Mensaje::kTipo));
  escribir(escritor, mensaje);
  if (!escritor.ok() || escritor.datos().size() > kMaximoDatagrama) {
    return false;
  }
  salida = std::move(escritor).soltar();
  return true;
}

std::optional<Marco> separar_datagrama(gsl::span<const std::uint8_t> datos);

}
