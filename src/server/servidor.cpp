#include "server/servidor.h"

#include <algorithm>
#include <array>
#include <future>
#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <variant>

#include <winsock2.h>

#include "common/archivos.h"
#include "common/cifrado/base32.h"
#include "common/cifrado/clave.h"
#include "common/cifrado/inicio.h"
#include "common/cifrado/llave.h"
#include "common/protocol/hostear.h"
#include "common/cifrado/totp.h"
#include "common/texto.h"
#include "common/utf.h"

#include "server/invitaciones.h"

namespace ventrik::servidor {
namespace {
using Reloj = std::chrono::steady_clock;
using protocolo::MotivoNegado;
using protocolo::TipoCanal;
using protocolo::TipoMensaje;

constexpr std::chrono::milliseconds kEsperaMaxima{500};
constexpr std::chrono::milliseconds kPausaSiFallaAceptar{100};
constexpr std::size_t kAceptadasPorVuelta = 64;
constexpr std::size_t kMaximoAntesDelSaludo = 16 * 1024;
constexpr int kLecturasPorVuelta = 16;
constexpr std::size_t kDatagramasPorVuelta = 256;
constexpr std::chrono::milliseconds kCadaCuantoRevisarVoz{100};
constexpr std::size_t kMaximoHistorial = protocolo::kMaximoCuerpo - 64;
constexpr std::chrono::seconds kEntreAvisos{1};
constexpr std::chrono::hours kVentanaDeIdentidadesNuevas{1};
constexpr std::size_t kMaximoIpsAnotadas = 4096;
static_assert(protocolo::kBytesSecretoSegundoPaso == cifrado::kBytesSecretoTotp &&
                  protocolo::kTopeCodigoSegundoPaso == cifrado::kTopeCodigoTotp,
              "El segundo paso del protocolo y el de TOTP tienen que coincidir");
static_assert(protocolo::kBytesDatosDeLlave == cifrado::kBytesDatosDeLlave &&
                  protocolo::kBytesDesafioDeLlave == cifrado::kBytesDesafioDeLlave,
              "La llave del protocolo y la de llave.h tienen que coincidir");
constexpr auto kTodos = static_cast<std::uint8_t>(SegundoPaso::todos);

LlaveGuardada* buscar_llave(std::vector<LlaveGuardada>& llaves, const cifrado::LlavePublica& llave) {
  const auto encontrada =
      std::find_if(llaves.begin(), llaves.end(), [&llave](const LlaveGuardada& cual) { return cual.llave == llave; });
  return encontrada == llaves.end() ? nullptr : &*encontrada;
}

cifrado::Secreto sacar_contrasena(std::string& texto) {
  cifrado::Secreto secreto(texto.size());
  std::transform(texto.begin(), texto.end(), secreto.bytes().begin(),
                 [](char letra) { return static_cast<std::uint8_t>(letra); });
  mbedtls_platform_zeroize(&texto[0], texto.size());
  texto.clear();
  return secreto;
}
constexpr std::chrono::hours kCadaCuantoVencer{1};

enum class Estado { cifrando, saludando, presentando, comprobando, conectada, cerrando, archivos, nodo };

template <std::size_t N>
bool iguales_en_tiempo_fijo(const std::array<std::uint8_t, N>& a, const std::array<std::uint8_t, N>& b) {
  std::uint8_t diferencia = 0;
  for (std::size_t i = 0; i < N; ++i) {
    diferencia = static_cast<std::uint8_t>(diferencia | (a[i] ^ b[i]));
  }
  return diferencia == 0;
}

bool mismos_canales(const std::vector<Canal>& a, const std::vector<Canal>& b) {
  return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](const Canal& x, const Canal& y) {
           return x.id == y.id && x.tipo == y.tipo && x.solo_admins == y.solo_admins;
         });
}

bool analiza(protocolo::EstadoAntivirus estado) {
  return estado == protocolo::EstadoAntivirus::listo || estado == protocolo::EstadoAntivirus::base_vieja;
}

std::uint32_t ms_entre(std::chrono::steady_clock::time_point desde, std::chrono::steady_clock::time_point hasta) {
  const auto pasados = std::chrono::duration_cast<std::chrono::milliseconds>(hasta - desde).count();
  return static_cast<std::uint32_t>(std::clamp<long long>(pasados, 0, 0xFFFFFFFFLL));
}

Derivar derivar_de(cifrado::SesionTls& tls) {
  return [&tls](gsl::span<const std::uint8_t> identidad, gsl::span<std::uint8_t> clave) {
    return tls.exportar(identidad, clave);
  };
}

std::uint64_t ahora_ms() {
  const auto desde_1970 = std::chrono::system_clock::now().time_since_epoch();
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(desde_1970).count());
}

protocolo::CanalInfo info_de(const Canal& canal) {
  return {canal.id, canal.nombre, canal.tipo, canal.solo_admins, canal.contador};
}

std::string solo_letras(std::string_view texto) {
  std::string letras;
  for (const char letra : texto) {
    if (letra != '-' && letra != ' ') {
      letras.push_back(letra >= 'a' && letra <= 'z' ? static_cast<char>(letra - 'a' + 'A') : letra);
    }
  }
  return letras;
}

Seguridad como_quedo(Base& base, Seguridad pedida) {
  pedida.opciones[Opcion::historial_cifrado] = base.historial_cifrado() ? 1 : 0;
  pedida.opciones[Opcion::sin_historial] = base.retencion() == Retencion::no_guardar ? 1 : 0;
  if (!es_valida(pedida)) {
    pedida.nivel = nivel_de(pedida.opciones);
  }
  return pedida;
}

bool pide_con(const Seguridad& seguridad, const UsuarioGuardado& usuario, bool reclama) {
  const auto pedido = static_cast<SegundoPaso>(seguridad.opciones[Opcion::segundo_paso]);
  return pedido == SegundoPaso::todos || (pedido == SegundoPaso::admins && (usuario.dueno || usuario.admin || reclama));
}

bool es_equipo_trivial(const Equipo& equipo) {
  return std::all_of(equipo.begin(), equipo.end(), [&equipo](std::uint8_t byte) { return byte == equipo[0]; });
}

bool lleva_contrasena(std::uint16_t tipo) {
  return tipo == static_cast<std::uint16_t>(TipoMensaje::presentarse) ||
         tipo == static_cast<std::uint16_t>(TipoMensaje::cambiar_contrasena_servidor) ||
         tipo == static_cast<std::uint16_t>(TipoMensaje::usar_invitacion) ||
         tipo == static_cast<std::uint16_t>(TipoMensaje::esperar_prueba_de_puerto);
}

bool es_identidad_corta(const ClaveDeUsuario& clave, std::string_view texto) {
  constexpr std::size_t kLetrasCortas = 16;
  const auto huella = cifrado::huella_de_publica(clave);
  const std::string buscada = solo_letras(texto);
  return huella && buscada.size() == kLetrasCortas && solo_letras(huella->a_texto()).compare(0, kLetrasCortas, buscada) == 0;
}

}

bool aplicar_en_la_base(Base& base, const Seguridad& seguridad) {
  const bool sin_historial = seguridad.opciones[Opcion::sin_historial] != 0;
  const Retencion antes = base.retencion();
  protocolo::ConfigDeArchivos elegida;
  if (!base.leer_config_de_archivos(elegida)) {
    elegida = protocolo::ConfigDeArchivos{};
  }
  const Retencion retencion = sin_historial                     ? Retencion::no_guardar
                              : antes == Retencion::no_guardar ? static_cast<Retencion>(elegida.retencion)
                                                               : antes;
  const bool retenido = retencion == antes || base.cambiar_retencion(retencion);
  if (retenido && retencion != antes && sin_historial) {
    base.borrar_viejos(ahora_ms());
  }
  return retenido && base.cifrar_historial(seguridad.opciones[Opcion::historial_cifrado] != 0);
}

void ping_contestado(MedidaDePing& medida, std::uint64_t marca, Instante ahora, std::chrono::milliseconds olvidar,
                     std::uint32_t techo_ms) {
  if (!medida.pendiente || marca != medida.marca) {
    return;
  }
  const std::uint32_t demora = ms_entre(medida.enviado, ahora);
  medida.pendiente = false;
  medida.contesta = true;
  medida.sin_respuesta = 0;
  if (medida.base_desde == Instante{} || ahora - medida.base_desde >= olvidar || demora <= medida.base_ms) {
    medida.base_ms = demora;
    medida.base_desde = ahora;
  }
  medida.de_mas_ms = std::max(medida.de_mas_ms, std::min(demora - medida.base_ms, techo_ms));
}

std::optional<std::uint32_t> demora_de_la_vuelta(MedidaDePing& medida, Instante ahora, std::uint32_t techo_ms,
                                                 std::uint32_t sin_respuesta_maximo) {
  std::uint32_t valor = medida.de_mas_ms;
  medida.de_mas_ms = 0;
  if (medida.pendiente) {
    medida.pendiente = false;
    if (medida.sin_respuesta < sin_respuesta_maximo) {
      ++medida.sin_respuesta;
    }
    if (medida.contesta && medida.sin_respuesta < sin_respuesta_maximo) {
      const std::uint32_t esperando = ms_entre(medida.enviado, ahora);
      valor = std::max(valor, esperando - std::min(esperando, medida.base_ms));
    }
  }
  if (!medida.contesta || medida.sin_respuesta >= sin_respuesta_maximo) {
    return std::nullopt;
  }
  return std::min(valor, techo_ms);
}

std::uint32_t percentil_de(std::vector<std::uint32_t> valores, std::uint32_t por_ciento) {
  if (valores.empty()) {
    return 0;
  }
  const std::size_t n = valores.size();
  const std::size_t posicion = std::min(n * std::min<std::size_t>(por_ciento, 100) / 100, n - 1);
  std::nth_element(valores.begin(), valores.begin() + static_cast<std::ptrdiff_t>(posicion), valores.end());
  return valores[posicion];
}

std::uint32_t demora_por_ip(std::vector<std::pair<IpDeTope, std::uint32_t>> demoras, std::uint32_t por_ciento) {
  std::sort(demoras.begin(), demoras.end());
  std::vector<std::uint32_t> menores;
  for (std::size_t i = 0; i < demoras.size(); ++i) {
    if (i == 0 || demoras[i].first != demoras[i - 1].first) {
      menores.push_back(demoras[i].second);
    }
  }
  return percentil_de(std::move(menores), por_ciento);
}

struct Servidor::Conexion {
  bool pendiente() const {
    return estado == Estado::cifrando || estado == Estado::saludando ||
           estado == Estado::presentando || estado == Estado::comprobando;
  }
  bool tiene_limite() const { return pendiente() || estado == Estado::cerrando; }
  bool es_dueno() const { return dueno && !sin_segundo_paso; }
  Persona persona() const { return Persona{es_dueno(), admin && !sin_segundo_paso, canal}; }
  protocolo::Rol rol() const {
    return es_dueno() ? protocolo::Rol::dueno : persona().admin ? protocolo::Rol::admin : protocolo::Rol::ninguno;
  }
  protocolo::UsuarioInfo info() const { return {id, nombre, canal, silencio, rol()}; }
  std::size_t por_enviar() const { return salida.size() - enviado; }
  bool segundo_paso_listo(const Registrado& yo) const {
    return (yo.segundo_paso && segundo_paso_hecho) || (llave && llave->con_pin && llave->confirmada);
  }

  struct LlaveUsada {
    cifrado::LlavePublica llave;
    std::uint32_t contador = 0;
    bool con_pin = false;
    bool confirmada = false;
  };

  red::Socket socket;
  red::Direccion origen;
  std::unique_ptr<cifrado::SesionTls> tls;
  Estado estado = Estado::cifrando;
  Reloj::time_point limite;
  Reloj::time_point ultimo_dato;
  protocolo::Ensamblador ensamblador{kMaximoCuerpoSaludoDeNodo};
  std::vector<std::uint8_t> salida;
  std::size_t enviado = 0;
  bool turno_global = false;
  bool quiere_escribir = false;
  bool datos_guardados = false;
  bool terminar = false;
  std::uint16_t protocolo = 0;
  std::uint64_t marca = 0;
  std::optional<protocolo::Presentarse> esperando;
  ClaveDeUsuario clave{};
  std::uint32_t id = 0;
  std::string nombre;
  std::wstring comparable;
  bool dueno = false;
  bool admin = false;
  bool sin_segundo_paso = false;
  bool segundo_paso_hecho = false;
  bool puede_configurar = false;
  bool confianza_sabida = false;
  bool esperando_llave = false;
  bool ip_conocida = false;
  bool ve_la_sala = false;
  std::optional<LlaveUsada> llave;
  Equipo equipo{};
  protocolo::FaltaSegundoPaso falta = protocolo::FaltaSegundoPaso::nada;
  std::optional<cifrado::Secreto> ofrecido;
  std::uint32_t canal = 0;
  std::uint32_t mirando = 0;
  std::uint8_t silencio = 0;
  std::vector<std::uint32_t> silenciados;
  Susurros susurros{};
  std::vector<std::uint32_t> novedades;
  Reloj::time_point ultimo_aviso{};
  Cubeta chat;
  Cubeta pedidos;
  Cubeta historial;
  Cubeta entrar_a_la_voz;
  Cubeta pases;
  std::optional<protocolo::Pase32> pase;
  std::optional<protocolo::Pase32> por_relay;
  Reloj::time_point pase_vence{};
  bool con_archivos = false;
  std::optional<PermisoDeArchivos> permiso_enviado;
  std::vector<std::uint8_t> sobrante;
  MedidaDePing ping;
  std::vector<std::uint8_t> saludo_binario;
  std::optional<protocolo::UsarInvitacion> invitacion;
  bool invitacion_usada = false;
  bool temporal = false;
};

Servidor::Servidor(cifrado::IdentidadServidor& identidad, Opciones opciones, Avisar avisar)
    : identidad_(identidad),
      opciones_(std::move(opciones)),
      avisar_(std::move(avisar)),
      proteccion_(opciones_.proteccion),
      comprobador_(despertador_, opciones_.comprobaciones_en_cola) {
  static_assert(FD_SETSIZE > 7 + kSocketsDelPuente, "");
  programa_minimo_fijo_ = opciones_.protocolo.programa_minimo;
  opciones_.conexiones_maximas =
      std::min(opciones_.conexiones_maximas, static_cast<std::size_t>(FD_SETSIZE - 8 - kSocketsDelPuente) -
                                                  std::min<std::size_t>(opciones_.nodo.a_la_vez, 64));
}

Servidor::~Servidor() {
  red_local_.cerrar();
  puente_.cerrar();
}

bool Servidor::escuchar() {
  for (std::size_t cual = 0; cual < configs_.size(); ++cual) {
    configs_[cual] = cifrado::ConfigTls::para_servidor(identidad_, static_cast<Algoritmo>(cual));
  }
  if (std::any_of(configs_.begin(), configs_.end(), [](const auto& config) { return !config; }) || !despertador_.ok() ||
      !protocolo::armar_mensaje(protocolo::CadenaDeClaves{opciones_.cadena}, marco_cadena_) ||
      !base_.arrancar(opciones_.archivo_base, opciones_.nombre_general, despertador_, std::move(clave_historial_),
                      cifrado::copiar(clave_archivos_.bytes()))) {
    return false;
  }
  struct Cargado {
    std::vector<protocolo::CanalInfo> canales;
    Retencion retencion = Retencion::siempre;
    std::optional<std::vector<UsuarioGuardado>> usuarios;
    std::string nombre;
    std::string contrasena;
    bool cifra = false;
    Seguridad seguridad;
    std::optional<std::vector<SegundoPasoGuardado>> segundos;
    std::optional<std::vector<LlavesDeUsuario>> llaves;
    std::optional<std::vector<LlavesDeUsuario>> sueltas;
    std::string quitado;
    std::string permitido;
    bool rehacer = false;
    bool bien = false;
    protocolo::ConfigDeArchivos config_archivos;
    std::vector<ArchivoGuardado> archivos;
    std::string carpeta_archivos;
    std::optional<protocolo::ConfigDeRed> config_red;
    std::vector<ReenvioUpnp> reenvios;
    LecturaDeLista config_lista;
  };
  std::promise<Cargado> cargado;
  auto futuro = cargado.get_future();
  if (!base_.pedir([&cargado, this](Base& base) -> std::function<void()> {
        std::optional<Seguridad> guardada;
        bool bien = (!opciones_.quitar_dueno || base.quitar_dueno()) &&
                    (opciones_.liberar_nombre.empty() || base.liberar_nombre(opciones_.liberar_nombre)) &&
                    (!es_nombre_valido(opciones_.nombre_servidor) ||
                     base.guardar_texto("nombre", opciones_.nombre_servidor)) &&
                    (!opciones_.poner_contrasena || base.guardar_texto("contrasena", *opciones_.poner_contrasena)) &&
                    base.leer_seguridad(guardada);
        Seguridad seguridad = opciones_.seguridad ? *opciones_.seguridad : guardada.value_or(Seguridad{});
        if (!guardada && !opciones_.seguridad) {
          cambiar_opcion(seguridad, Opcion::sin_historial, base.retencion() == Retencion::no_guardar);
          cambiar_opcion(seguridad, Opcion::historial_cifrado, base.historial_cifrado());
        }
        if (opciones_.segundo_paso) {
          cambiar_opcion(seguridad, Opcion::segundo_paso, static_cast<std::uint8_t>(*opciones_.segundo_paso));
        }
        if (opciones_.cifrar_historial) {
          cambiar_opcion(seguridad, Opcion::historial_cifrado, *opciones_.cifrar_historial);
        }
        bien = bien && aplicar_en_la_base(base, seguridad) && base.guardar_seguridad(seguridad) &&
               (!guardada || guardada->opciones == seguridad.opciones || opciones_.seguridad ||
                base.anotar({protocolo::Seguridad::config_cambiada, ahora_ms(), {}, {}}));
        base.borrar_invitaciones_vencidas(ahora_ms());
        auto usuarios = base.usuarios(ahora_ms());
        std::string quitado;
        std::string permitido;
        for (const auto& usuario : usuarios.value_or(std::vector<UsuarioGuardado>())) {
          if (es_identidad_corta(usuario.clave, opciones_.quitar_segundo_paso) && base.quitar_segundo_paso(usuario.clave) &&
              base.anotar({protocolo::Seguridad::segundo_paso_quitado, ahora_ms(), {}, usuario.nombre})) {
            quitado = usuario.nombre;
          }
          if (es_identidad_corta(usuario.clave, opciones_.permitir_segundo_paso) && base.confiar_equipos(usuario.clave)) {
            permitido = usuario.nombre;
          }
        }
        protocolo::ConfigDeArchivos config_archivos;
        if (!base.leer_config_de_archivos(config_archivos)) {
          config_archivos = protocolo::ConfigDeArchivos{};
        }
        std::vector<ArchivoGuardado> archivos;
        for (auto estado = static_cast<int>(protocolo::EstadoArchivo::subiendo);
             estado <= static_cast<int>(protocolo::kUltimoEstadoArchivo); ++estado) {
          auto en_estado = base.archivos_en(static_cast<protocolo::EstadoArchivo>(estado));
          bien = en_estado.has_value() && bien;
          for (auto& archivo : en_estado.value_or(std::vector<ArchivoGuardado>())) {
            archivos.push_back(std::move(archivo));
          }
        }
        cargado.set_value({base.canales(), base.retencion(), std::move(usuarios), base.texto_guardado("nombre"),
                           base.texto_guardado("contrasena"), base.historial_cifrado(), seguridad,
                           base.segundos_pasos(), base.llaves(), base.generaciones_sueltas(), quitado, permitido,
                           base.texto_guardado("rehacer_contrasena") == "1", bien, config_archivos,
                           std::move(archivos), base.texto_guardado("carpeta_archivos"), base.leer_config_de_red(),
                           base.reenvios_upnp(), base.leer_config_de_lista()});
        return {};
      }, true)) {
    return false;
  }
  auto [canales, retencion, usuarios, nombre, contrasena, cifra, seguridad, segundos, llaves, sueltas, quitado, permitido,
        rehacer, bien, config_archivos, archivos, carpeta_archivos, config_red, reenvios, config_lista] = futuro.get();
  config_archivos_ = config_archivos;
  contrasena_ = contrasena.empty() ? std::nullopt : leer_contrasena(contrasena);
  if (!config_lista) {
    avisar(Evento::lista_danada, red::Direccion{});
  }
  if (!bien || !usuarios || !segundos || !llaves || !sueltas || !config_red || !config_lista || (!contrasena.empty() && !contrasena_)) {
    return false;
  }
  config_red_ = std::move(*config_red);
  reenvios_upnp_ = std::move(reenvios);
  config_lista_ = std::move(*config_lista);
  for (const auto& suelta : *sueltas) {
    generaciones_sueltas_[suelta.clave] = suelta.generacion;
  }
  seguridad_ = seguridad;
  segundo_paso_quitado_ = quitado;
  segundo_paso_permitido_ = permitido;
  if (contrasena_ && !comprobador_.arrancar()) {
    return false;
  }
  rehacer_contrasena_ = rehacer && contrasena_;
  retencion_ = retencion;
  historial_cifrado_ = cifra;
  nombre_ = es_nombre_valido(nombre) ? nombre : opciones_.nombre_de_fabrica;
  for (auto& usuario : *usuarios) {
    std::wstring comparable = nombre_para_comparar(usuario.nombre);
    registrados_.push_back(Registrado{std::move(usuario), std::nullopt, std::move(comparable)});
  }
  for (auto& guardado : *segundos) {
    const auto yo = registrado_de(guardado.clave);
    if (yo != registrados_.end()) {
      yo->segundo_paso = std::move(guardado);
    }
  }
  for (auto& suyas : *llaves) {
    const auto yo = registrado_de(suyas.clave);
    if (yo != registrados_.end()) {
      yo->generacion = suyas.generacion;
      yo->llaves = std::move(suyas.llaves);
    }
  }
  for (auto& canal : canales) {
    canales_.push_back(Canal{canal.id, canal.nombre, nombre_para_comparar(canal.nombre),
                             canal.tipo, canal.solo_admins, canal.contador});
  }
  if (puede_entrar(canales_, kCanalGeneral)) {
    return false;
  }
  const bool abiertos = abrir_sockets();
  voz_ = std::make_unique<Voz>(opciones_.voz, [this](const red::Direccion& destino,
                                                     gsl::span<const std::uint8_t> datos) {
    red::enviar_a(udp_para(destino), destino, datos);
  });
  if (!abiertos || !voz_->ok()) {
    escucha_ = red::Socket();
    escucha_otra_ = red::Socket();
    return false;
  }
  red_local_.abrir(config_red_);
  puente_.tope_de_conexiones(opciones_.conexiones_maximas);
  puente_.iniciar(config_red_, identidad_,
                  [this](const red::Direccion& destino, gsl::span<const std::uint8_t> datos) {
                    return red::enviar_a(udp_para(destino), destino, datos);
                  },
                  Reloj::now());
  if (!opciones_.programa_upnp.empty()) {
    upnp_ = std::make_unique<TrabajoUpnp>(opciones_.programa_upnp, opciones_.carpeta_upnp);
    if (config_red_.upnp || !reenvios_upnp_.empty()) {
      pedir_upnp();
    }
  }
  aplicar_seguridad(seguridad_);
  if (!opciones_.archivo_publico.empty()) {
    escribir_archivo_completo(opciones_.archivo_publico, datos_publicos());
  }
  base_.limitar(opciones_.pedidos_en_la_base);
  if (!opciones_.archivos.carpeta.empty()) {
    if (!carpeta_archivos.empty() && !a_utf16(carpeta_archivos).empty()) {
      opciones_.archivos.carpeta = a_utf16(carpeta_archivos) + kSubcarpetaArchivos;
    }
    std::optional<cifrado::Boveda> maestra;
    if (clave_archivos_.size() == cifrado::kBytesBoveda) {
      maestra.emplace(cifrado::copiar(clave_archivos_.bytes()));
    }
    archivos_ = std::make_unique<Archivos>(
        opciones_.archivos, [this](ServicioBase::Trabajo trabajo) { return base_.pedir(std::move(trabajo)); },
        despertador_);
    canales_enviados_ = canales_;
    if (!archivos_->arrancar(std::move(archivos), std::move(maestra), reglas_de_archivos(), canales_)) {
      archivos_.reset();
    }
  }
  return true;
}

std::vector<std::uint8_t> Servidor::datos_publicos() const {
  return protocolo::armar_datos_publicos({identidad_.huella().bytes(), puerto_, nombre_});
}

void Servidor::avisar(Evento evento, const red::Direccion& origen) {
  if (avisar_) {
    avisar_(evento, origen, std::string());
  }
}

void Servidor::avisar(Evento evento, const Conexion& conexion) {
  if (avisar_) {
    avisar_(evento, conexion.origen, conexion.nombre);
  }
}

void Servidor::falla(const red::Direccion& origen) {
  if (proteccion_.fallo(origen, Reloj::now())) {
    avisar(Evento::bloqueada, origen);
    anotar({protocolo::Seguridad::ip_bloqueada, ahora_ms(), {}, red::a_texto(origen)});
    puente_.cortar(origen, static_cast<std::uint32_t>(opciones_.proteccion.tiempo_de_bloqueo.count()));
  }
}

void Servidor::correr(const std::atomic<bool>& seguir) {
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
  while (seguir.load() && escucha_.valido()) {
    fd_set lectura;
    fd_set escritura;
    FD_ZERO(&lectura);
    FD_ZERO(&escritura);
    FD_SET(static_cast<SOCKET>(despertador_.socket().get()), &lectura);
    FD_SET(static_cast<SOCKET>(udp_.get()), &lectura);
    if (udp_otra_.valido()) {
      FD_SET(static_cast<SOCKET>(udp_otra_.get()), &lectura);
    }
    if (const red::Socket* local = red_local_.socket()) {
      FD_SET(static_cast<SOCKET>(local->get()), &lectura);
    }
    auto espera = kEsperaMaxima;
    const auto ahora = Reloj::now();
    if (ahora >= aceptar_desde_) {
      FD_SET(static_cast<SOCKET>(escucha_.get()), &lectura);
      if (escucha_otra_.valido()) {
        FD_SET(static_cast<SOCKET>(escucha_otra_.get()), &lectura);
      }
    } else {
      espera = std::min(espera, std::chrono::duration_cast<std::chrono::milliseconds>(
                                    aceptar_desde_ - ahora));
    }
    for (const red::Socket* socket : puente_.para_leer()) {
      FD_SET(static_cast<SOCKET>(socket->get()), &lectura);
    }
    for (const red::Socket* socket : puente_.para_escribir()) {
      FD_SET(static_cast<SOCKET>(socket->get()), &escritura);
    }
    for (const red::Socket* socket : anotaciones_.para_leer()) {
      FD_SET(static_cast<SOCKET>(socket->get()), &lectura);
    }
    for (const red::Socket* socket : anotaciones_.para_escribir()) {
      FD_SET(static_cast<SOCKET>(socket->get()), &escritura);
    }
    if (const red::Socket* socket = nodo_.socket_de_salida()) {
      FD_SET(static_cast<SOCKET>(socket->get()), &lectura);
      if (nodo_.salida_quiere_escribir()) {
        FD_SET(static_cast<SOCKET>(socket->get()), &escritura);
      }
    }
    espera = std::min(espera, std::max(std::chrono::milliseconds{0},
                                       std::chrono::ceil<std::chrono::milliseconds>(puente_.espera(ahora) - ahora)));
    for (const auto& conexion : conexiones_) {
      const auto s = static_cast<SOCKET>(conexion->socket.get());
      if (conexion->quiere_escribir || conexion->por_enviar() > 0) {
        FD_SET(s, &escritura);
      }
      if (!conexion->quiere_escribir) {
        FD_SET(s, &lectura);
      }
      if (conexion->datos_guardados) {
        espera = std::chrono::milliseconds{0};
      }
      if (!conexion->novedades.empty()) {
        espera = std::min(espera, std::max(std::chrono::milliseconds{0},
                                           std::chrono::ceil<std::chrono::milliseconds>(
                                               conexion->ultimo_aviso + kEntreAvisos - ahora)));
      }
      const auto limite = conexion->tiene_limite() ? conexion->limite
                          : conexion->estado == Estado::conectada
                              ? conexion->ultimo_dato + opciones_.inactividad
                              : Reloj::time_point::max();
      if (limite != Reloj::time_point::max()) {
        const auto falta = std::chrono::duration_cast<std::chrono::milliseconds>(limite - ahora);
        espera = std::max(std::chrono::milliseconds{0}, std::min(espera, falta));
      }
    }
    timeval tiempo = {};
    tiempo.tv_sec = static_cast<long>(espera.count() / 1000);
    tiempo.tv_usec = static_cast<long>((espera.count() % 1000) * 1000);
    if (select(0, &lectura, &escritura, nullptr, &tiempo) < 0) {
      FD_ZERO(&lectura);
      FD_ZERO(&escritura);
      Sleep(50);
    }

    if (FD_ISSET(static_cast<SOCKET>(despertador_.socket().get()), &lectura)) {
      despertador_.vaciar();
    }
    if (FD_ISSET(static_cast<SOCKET>(udp_.get()), &lectura)) {
      atender_udp(udp_);
    }
    if (udp_otra_.valido() && FD_ISSET(static_cast<SOCKET>(udp_otra_.get()), &lectura)) {
      atender_udp(udp_otra_);
    }
    atender_red(Reloj::now());
    renovar_claves();
    vencer_identidades();
    terminar_comprobaciones();
    base_.atender_respuestas();
    atender_archivos();
    for (std::size_t i = 0; i < conexiones_.size(); ++i) {
      auto& conexion = *conexiones_[i];
      const auto s = static_cast<SOCKET>(conexion.socket.get());
      if (!conexion.terminar && (FD_ISSET(s, &lectura) || FD_ISSET(s, &escritura) ||
                                 conexion.datos_guardados)) {
        avanzar(conexion);
      }
    }
    if (FD_ISSET(static_cast<SOCKET>(escucha_.get()), &lectura)) {
      aceptar_nuevas(escucha_);
    }
    if (escucha_otra_.valido() && FD_ISSET(static_cast<SOCKET>(escucha_otra_.get()), &lectura)) {
      aceptar_nuevas(escucha_otra_);
    }
    avisar_novedades();
    sincronizar_archivos();
    revisar_antivirus();
    medir_freno();

    const auto despues = Reloj::now();
    for (auto& conexion : conexiones_) {
      if (conexion->terminar) {
        continue;
      }
      if (conexion->tiene_limite() && despues >= conexion->limite) {
        if (conexion->pendiente()) {
          avisar(Evento::tiempo_vencido, conexion->origen);
          if (conexion->estado != Estado::comprobando) {
            falla(conexion->origen);
          }
        }
        conexion->terminar = true;
      } else if (conexion->estado == Estado::conectada &&
                 despues - conexion->ultimo_dato > opciones_.inactividad) {
        avisar(Evento::sin_respuesta, *conexion);
        conexion->terminar = true;
      } else if (conexion->estado == Estado::nodo && !nodo_.sigue(conexion->id, despues)) {
        conexion->terminar = true;
      }
    }
    quitar_terminadas();
  }
  for (const auto& conexion : conexiones_) {
    if (conexion->estado == Estado::conectada) {
      conexion->terminar = true;
      anotar_salida(conexion->clave);
    }
  }
  conexiones_.clear();
  if (upnp_ && (config_red_.upnp || !reenvios_upnp_.empty())) {
    if (const auto respuesta = upnp_->hacer_ya(pedido_upnp(protocolo::AccionUpnp::quitar))) {
      guardar_upnp(*respuesta);
    }
  }
}

void Servidor::quitar_terminadas() {
  std::vector<std::uint32_t> se_fueron;
  for (const auto& conexion : conexiones_) {
    if (conexion->terminar && conexion->estado == Estado::nodo) {
      nodo_.soltar(conexion->id);
    }
    if (conexion->terminar && conexion->por_relay) {
      puente_.salio(*conexion->por_relay);
    }
    if (conexion->terminar && conexion->estado == Estado::conectada) {
      se_fueron.push_back(conexion->id);
      avisar(Evento::salio, *conexion);
      anotar_salida(conexion->clave);
      if (conexion->con_archivos && archivos_) {
        archivos_->cerrar(conexion->id);
      }
    }
  }
  conexiones_.erase(std::remove_if(conexiones_.begin(), conexiones_.end(),
                                   [](const auto& conexion) { return conexion->terminar; }),
                    conexiones_.end());
  for (const std::uint32_t id : se_fueron) {
    sin_voz(id);
    difundir(protocolo::UsuarioSalio{id});
  }
}

bool Servidor::puede_conectarse(const red::Direccion& origen) {
  const auto veredicto = proteccion_.nueva_conexion(origen, Reloj::now());
  if (veredicto.decision != Decision::aceptar) {
    if (veredicto.avisar) {
      avisar(veredicto.decision == Decision::bloqueada ? Evento::rechazo_bloqueada
             : veredicto.decision == Decision::ocupado ? Evento::ocupado
                                                       : Evento::demasiado_rapido,
             origen);
    }
    return false;
  }
  const std::size_t nodos = std::min(nodo_.entrantes(), conexiones_.size());
  if (conexiones_.size() - nodos >= opciones_.conexiones_maximas ||
      conexiones_.size() >= opciones_.conexiones_maximas + std::min<std::size_t>(opciones_.nodo.a_la_vez, 64)) {
    avisar(Evento::lleno, origen);
    return false;
  }
  std::size_t pendientes = 0;
  std::size_t pendientes_de_esta_ip = 0;
  std::size_t de_esta_ip = 0;
  for (const auto& otra : conexiones_) {
    const bool misma_ip = ip_de_tope(otra->origen) == ip_de_tope(origen);
    pendientes += otra->pendiente() ? 1 : 0;
    pendientes_de_esta_ip += otra->pendiente() && misma_ip ? 1 : 0;
    de_esta_ip += misma_ip ? 1 : 0;
  }
  if (de_esta_ip >= opciones_.conexiones_por_ip) {
    avisar(Evento::demasiadas_por_ip, origen);
    return false;
  }
  if (pendientes >= opciones_.pendientes_en_total ||
      pendientes_de_esta_ip >= opciones_.pendientes_por_ip) {
    avisar(Evento::demasiadas_pendientes, origen);
    return false;
  }
  return true;
}

bool Servidor::sumar_conexion(red::Socket socket, const red::Direccion& origen, std::optional<protocolo::Pase32> por_relay) {
  auto conexion = std::make_unique<Conexion>();
  conexion->socket = std::move(socket);
  conexion->origen = origen;
  conexion->por_relay = por_relay;
  conexion->tls = std::make_unique<cifrado::SesionTls>(*configs_[seguridad_.opciones[Opcion::algoritmo] % configs_.size()],
                                                       conexion->socket.get());
  conexion->limite = Reloj::now() + opciones_.tiempo_para_saludar;
  if (conexion->tls->ok()) {
    conexiones_.push_back(std::move(conexion));
    return true;
  }
  return false;
}

void Servidor::aceptar_nuevas(const red::Socket& escucha) {
  for (std::size_t vuelta = 0; vuelta < kAceptadasPorVuelta; ++vuelta) {
    bool fallo = false;
    auto aceptada = red::aceptar(escucha, fallo);
    if (!aceptada) {
      if (fallo) {
        aceptar_desde_ = Reloj::now() + kPausaSiFallaAceptar;
      }
      return;
    }
    const red::Direccion origen = aceptada->second;
    if (puede_conectarse(origen)) {
      sumar_conexion(std::move(aceptada->first), origen, std::nullopt);
    }
  }
}

void Servidor::atender_udp(const red::Socket& udp) {
  std::array<std::uint8_t, protocolo::kMaximoDatagrama> datagrama{};
  for (std::size_t vuelta = 0; vuelta < kDatagramasPorVuelta; ++vuelta) {
    const auto recibido = red::recibir_de(udp, datagrama);
    if (!recibido) {
      return;
    }
    const auto datos = gsl::span<const std::uint8_t>(datagrama).first(recibido->largo);
    if (atender_control_udp(datos, recibido->origen)) {
      continue;
    }
    const auto atada = voz_->recibir(recibido->origen, datos, Reloj::now());
    if (const Conexion* conexion = atada ? buscar_conectada(*atada) : nullptr) {
      avisar(Evento::voz_conectada, *conexion);
    }
  }
}

void Servidor::renovar_claves() {
  const auto ahora = Reloj::now();
  if (ahora < revisar_voz_en_) {
    return;
  }
  revisar_voz_en_ = ahora + kCadaCuantoRevisarVoz;
  renovar(voz_->revisar(ahora));
}

void Servidor::renovar(const std::vector<std::uint32_t>& ids) {
  const auto ahora = Reloj::now();
  for (const std::uint32_t id : ids) {
    Conexion* conexion = buscar_conectada(id);
    const auto clave = conexion != nullptr ? voz_->renovar(id, ahora, derivar_de(*conexion->tls)) : std::nullopt;
    if (clave) {
      encolar(*conexion, *clave);
    } else if (conexion != nullptr) {
      sin_voz(id);
    }
  }
}

void Servidor::avanzar(Conexion& conexion) {
  conexion.quiere_escribir = false;
  conexion.datos_guardados = false;
  if (conexion.estado == Estado::cifrando) {
    if (!conexion.turno_global) {
      const PrimerByte primero = mirar_primer_byte(conexion.socket, conexion.origen, conexion.saludo_binario);
      if (primero != PrimerByte::tls) {
        conexion.terminar = primero == PrimerByte::cerrar;
        if (!conexion.saludo_binario.empty() && conexion.saludo_binario.front() == protocolo::kSaludoComprobacion) {
          conexion.limite = std::min(conexion.limite, Reloj::now() + opciones_.tiempo_para_comprobacion);
        }
        return;
      }
      const auto veredicto = proteccion_.empezar_saludo(conexion.origen, Reloj::now());
      if (veredicto.decision != Decision::aceptar) {
        if (veredicto.avisar) {
          avisar(Evento::ocupado, conexion.origen);
        }
        conexion.terminar = true;
        return;
      }
      conexion.turno_global = true;
    }
    switch (conexion.tls->apreton()) {
      case cifrado::Paso::listo:
        conexion.estado = Estado::saludando;
        break;
      case cifrado::Paso::esperar_lectura:
        revisar_lo_recibido(conexion);
        return;
      case cifrado::Paso::esperar_escritura:
        conexion.quiere_escribir = true;
        revisar_lo_recibido(conexion);
        return;
      case cifrado::Paso::cerrado:
      case cifrado::Paso::error:
        avisar(Evento::rechazo_cifrado, conexion.origen);
        falla(conexion.origen);
        conexion.terminar = true;
        return;
    }
  }
  if (!enviar_pendiente(conexion)) {
    return;
  }

  std::array<std::uint8_t, 4096> recibido{};
  int lecturas = 0;
  bool corto_por_tope = false;
  while (!conexion.terminar && conexion.estado != Estado::cerrando && conexion.estado != Estado::archivos) {
    if (lecturas++ == kLecturasPorVuelta) {
      corto_por_tope = true;
      break;
    }
    std::size_t leidos = 0;
    const auto paso = conexion.tls->leer(recibido, leidos);
    if (paso == cifrado::Paso::listo) {
      conexion.ultimo_dato = Reloj::now();
      auto datos = gsl::span<const std::uint8_t>(recibido).first(leidos);
      while (auto marco = conexion.ensamblador.siguiente(datos)) {
        atender(conexion, *marco);
        if (lleva_contrasena(marco->tipo)) {
          cifrado::borrar(marco->cuerpo);
        }
        if (conexion.terminar || conexion.estado == Estado::cerrando || conexion.estado == Estado::archivos) {
          break;
        }
      }
      if (conexion.estado == Estado::archivos) {
        conexion.sobrante.assign(datos.begin(), datos.end());
      }
      cifrado::borrar(gsl::span<std::uint8_t>(recibido).first(leidos));
      if (conexion.ensamblador.error()) {
        avisar(conexion.estado == Estado::conectada ? Evento::desconectada : Evento::rechazo_saludo,
               conexion.origen);
        falla(conexion.origen);
        conexion.terminar = true;
      }
      continue;
    }
    if (paso == cifrado::Paso::esperar_escritura) {
      conexion.quiere_escribir = true;
    } else if (paso != cifrado::Paso::esperar_lectura) {
      if (conexion.estado != Estado::conectada) {
        avisar(Evento::rechazo_saludo, conexion.origen);
        falla(conexion.origen);
      }
      conexion.terminar = true;
    }
    break;
  }
  if (conexion.estado == Estado::archivos) {
    entregar_archivos(conexion);
    return;
  }
  conexion.datos_guardados = corto_por_tope && !conexion.terminar &&
                             conexion.tls->hay_datos_guardados();
  enviar_pendiente(conexion);
  revisar_lo_recibido(conexion);
}

void Servidor::revisar_lo_recibido(Conexion& conexion) {
  if (!conexion.terminar && conexion.pendiente() &&
      conexion.tls->bytes_recibidos() > kMaximoAntesDelSaludo) {
    avisar(conexion.estado == Estado::cifrando ? Evento::rechazo_cifrado : Evento::rechazo_saludo,
           conexion.origen);
    falla(conexion.origen);
    conexion.terminar = true;
  }
}

void Servidor::atender(Conexion& conexion, const protocolo::Marco& marco) {
  switch (conexion.estado) {
    case Estado::saludando:
      atender_hola(conexion, marco);
      return;
    case Estado::presentando:
      atender_presentacion(conexion, marco);
      return;
    case Estado::conectada:
      atender_pedido(conexion, marco);
      return;
    case Estado::cifrando:
    case Estado::comprobando:
    case Estado::cerrando:
    case Estado::archivos:
      return;
    case Estado::nodo: {
      std::vector<std::uint8_t> salida;
      const auto paso = nodo_.recibir(conexion.id, marco.tipo, marco.cuerpo, fecha_de_nodo(), Reloj::now(), salida);
      if (!salida.empty()) {
        encolar_bytes(conexion, salida);
      }
      if (paso == PasoDeNodo::falla) {
        falla(conexion.origen);
      }
      if (paso == PasoDeNodo::falla || paso == PasoDeNodo::cortar) {
        conexion.terminar = true;
      } else if (paso == PasoDeNodo::listo) {
        cerrar_con_respuesta(conexion);
      }
      return;
    }
  }
}

void Servidor::atender_hola(Conexion& conexion, const protocolo::Marco& marco) {
  if (marco.tipo == static_cast<std::uint16_t>(TipoMensaje::nodo_hola)) {
    std::vector<std::uint8_t> salida;
    conexion.id = proximo_id_++;
    const auto paso = nodo_.atender_hola(conexion.id, conexion.origen, marco.cuerpo,
                                         protocolo::puede_ser_nodo(opciones_.clasica, config_red_, config_lista_),
                                         fecha_de_nodo(), Reloj::now(), salida);
    if (paso == HolaDeNodo::falla) {
      falla(conexion.origen);
      conexion.terminar = true;
      return;
    }
    if (!salida.empty()) {
      encolar_bytes(conexion, salida);
    }
    if (paso == HolaDeNodo::atendido) {
      conexion.estado = Estado::nodo;
      conexion.ensamblador.cambiar_maximo(protocolo::kMaximoCuerpoNodo);
    } else {
      cerrar_con_respuesta(conexion);
    }
    return;
  }
  std::optional<protocolo::Hola> hola;
  if (marco.tipo == static_cast<std::uint16_t>(TipoMensaje::hola)) {
    hola = protocolo::leer_hola(marco.cuerpo);
  }
  const auto respuesta =
      hola ? protocolo::negociar(*hola, opciones_.protocolo)
           : std::variant<protocolo::Bienvenida, protocolo::Rechazo>(
                 protocolo::Rechazo{protocolo::MotivoRechazo::saludo_invalido, {}});
  if (const auto* bienvenida = std::get_if<protocolo::Bienvenida>(&respuesta)) {
    protocolo::Escritor cuerpo;
    protocolo::escribir(cuerpo, *bienvenida);
    std::vector<std::uint8_t> marco_bienvenida;
    if (!cuerpo.ok() ||
        !protocolo::armar_marco(static_cast<std::uint16_t>(TipoMensaje::bienvenida),
                                cuerpo.datos(), marco_bienvenida)) {
      conexion.terminar = true;
      return;
    }
    encolar_bytes(conexion, marco_bienvenida);
    encolar_bytes(conexion, marco_cadena_);
    conexion.protocolo = bienvenida->protocolo;
    conexion.estado = Estado::presentando;
    const bool conocida = proteccion_.conocida(conexion.origen, Reloj::now());
    const auto esperan = [](const auto& otra) { return otra->pendiente() && otra->esperando_llave; };
    const auto cuantas = [&](bool sin_conocer) {
      return static_cast<std::size_t>(std::count_if(conexiones_.begin(), conexiones_.end(), [&](const auto& otra) {
        return esperan(otra) && (!sin_conocer || !otra->ip_conocida);
      }));
    };
    if ((hola->funciones & protocolo::kFuncionLlave) != 0 && cuantas(false) < opciones_.esperando_llave &&
        (conocida || cuantas(true) < opciones_.esperando_llave_sin_conocer) &&
        std::none_of(conexiones_.begin(), conexiones_.end(), [&](const auto& otra) {
          return esperan(otra) && ip_de_tope(otra->origen) == ip_de_tope(conexion.origen);
        })) {
      conexion.esperando_llave = true;
      conexion.ip_conocida = conocida;
      conexion.limite = Reloj::now() + opciones_.tiempo_para_la_llave;
    }
    conexion.ensamblador.cambiar_maximo(protocolo::kMaximoCuerpoPresentacion);
    avisar(Evento::conectada, conexion.origen);
    return;
  }
  const auto& rechazo = std::get<protocolo::Rechazo>(respuesta);
  if (rechazo.motivo == protocolo::MotivoRechazo::saludo_invalido) {
    falla(conexion.origen);
  }
  protocolo::Escritor cuerpo;
  protocolo::escribir(cuerpo, rechazo);
  std::vector<std::uint8_t> marco_rechazo;
  if (cuerpo.ok() && protocolo::armar_marco(static_cast<std::uint16_t>(TipoMensaje::rechazo),
                                            cuerpo.datos(), marco_rechazo)) {
    encolar_bytes(conexion, marco_rechazo);
  }
  cerrar_con_respuesta(conexion);
  avisar(Evento::rechazo_saludo, conexion.origen);
}

void Servidor::atender_presentacion(Conexion& conexion, const protocolo::Marco& marco) {
  if (marco.tipo == static_cast<std::uint16_t>(TipoMensaje::usar_invitacion)) {
    if (conexion.invitacion) {
      error_de_protocolo(conexion);
      return;
    }
    conexion.invitacion = protocolo::leer_mensaje<protocolo::UsarInvitacion>(marco.cuerpo);
    if (!conexion.invitacion) {
      error_de_protocolo(conexion);
    }
    return;
  }
  if (marco.tipo == static_cast<std::uint16_t>(TipoMensaje::abrir_con_pase)) {
    atender_pase(conexion, marco);
    return;
  }
  auto presentacion =
      marco.tipo == static_cast<std::uint16_t>(TipoMensaje::presentarse)
          ? protocolo::leer_mensaje<protocolo::Presentarse>(marco.cuerpo)
          : std::nullopt;
  if (!presentacion) {
    avisar(Evento::rechazo_saludo, conexion.origen);
    falla(conexion.origen);
    conexion.terminar = true;
    return;
  }
  using protocolo::MotivoPresentacion;
  std::array<std::uint8_t, protocolo::kBytesValorDeConexion> valor{};
  const bool con_llave = presentacion->llave.has_value();
  const bool hay_valor = conexion.tls->valor_para_identidad(valor, con_llave);
  auto firmado = hay_valor && !con_llave ? protocolo::lo_que_se_firma(*presentacion, conexion.protocolo,
                                                                      identidad_.huella().bytes(), valor)
                                         : std::vector<std::uint8_t>();
  const bool firmada =
      !firmado.empty() && cifrado::verificar_firma(presentacion->clave, firmado, presentacion->firma);
  mbedtls_platform_zeroize(firmado.data(), firmado.size());
  const auto motivo = !hay_valor ? std::optional<MotivoPresentacion>(MotivoPresentacion::firma_invalida)
                      : con_llave ? revisar_llave(conexion, *presentacion, valor)
                      : firmada   ? std::nullopt
                                  : std::optional<MotivoPresentacion>(MotivoPresentacion::firma_invalida);
  cifrado::Secreto contrasena = sacar_contrasena(presentacion->contrasena);
  if (motivo) {
    rechazar_presentacion(conexion, *motivo);
    if (*motivo == MotivoPresentacion::firma_invalida) {
      avisar(Evento::firma_invalida, conexion.origen);
    }
    if (*motivo == MotivoPresentacion::firma_invalida || *motivo == MotivoPresentacion::llave_clonada) {
      falla(conexion.origen);
    }
    return;
  }
  continuar_presentacion(conexion, std::move(*presentacion), std::move(contrasena));
}

std::optional<protocolo::MotivoPresentacion> Servidor::revisar_llave(Conexion& conexion,
                                                                     const protocolo::Presentarse& presentacion,
                                                                     gsl::span<const std::uint8_t> valor) {
  using protocolo::MotivoPresentacion;
  const auto& entrada = *presentacion.llave;
  const auto yo = registrado_de(presentacion.clave);
  const bool conocida = yo != registrados_.end();
  const std::uint32_t minima = conocida ? yo->generacion : generacion_suelta(presentacion.clave);
  const LlaveGuardada* guardada =
      conocida && presentacion.generacion == minima ? buscar_llave(yo->llaves, entrada.llave) : nullptr;
  const auto desafio = protocolo::desafio_de_llave(presentacion, conexion.protocolo, identidad_.huella().bytes(), valor);
  if (!desafio ||
      std::equal(entrada.llave.clave.begin(), entrada.llave.clave.end(), presentacion.clave.begin(),
                 presentacion.clave.end()) ||
      !cifrado::verificar_permiso(presentacion.clave, entrada.llave, presentacion.generacion, 0, entrada.permiso)) {
    return MotivoPresentacion::firma_invalida;
  }
  const auto verificada = cifrado::verificar_llave(entrada.llave, guardada != nullptr ? guardada->contador : 0, *desafio,
                                                   entrada.datos, entrada.firma);
  if (verificada.resultado == cifrado::ResultadoLlave::posible_llave_clonada && conocida) {
    const protocolo::AvisoDeSeguridad aviso{protocolo::Seguridad::posible_llave_clonada, ahora_ms(), yo->guardado.nombre,
                                            {}};
    anotar(aviso);
    avisar_al_dueno(aviso);
    if (!yo->guardado.dueno) {
      avisar_a(yo->guardado.clave, aviso);
    }
    if (avisar_) {
      avisar_(Evento::llave_clonada, conexion.origen, yo->guardado.nombre);
    }
    return MotivoPresentacion::llave_clonada;
  }
  if (verificada.resultado != cifrado::ResultadoLlave::valida) {
    return MotivoPresentacion::firma_invalida;
  }
  if (presentacion.generacion < minima || presentacion.generacion > cifrado::generacion_tope(ahora_ms())) {
    return MotivoPresentacion::llave_anulada;
  }
  if (guardada == nullptr && conocida && presentacion.generacion == minima &&
      yo->llaves.size() >= kMaximoLlavesPorUsuario) {
    return MotivoPresentacion::lleno;
  }
  conexion.llave = Conexion::LlaveUsada{entrada.llave, verificada.contador, verificada.segundo_paso,
                                        guardada != nullptr && guardada->confirmada};
  return std::nullopt;
}

void Servidor::continuar_presentacion(Conexion& conexion, protocolo::Presentarse presentacion,
                                      std::optional<cifrado::Secreto> contrasena) {
  auto yo = std::find_if(registrados_.begin(), registrados_.end(), [&presentacion](const Registrado& registrado) {
    return registrado.guardado.clave == presentacion.clave;
  });
  const bool ya_es_dueno = yo != registrados_.end() && yo->guardado.dueno;
  const bool reclama = presentacion.codigo_dueno && !ya_es_dueno;
  if (reclama && (tiene_dueno() || !opciones_.codigo_dueno ||
                  !(*opciones_.codigo_dueno == cifrado::CodigoDueno(*presentacion.codigo_dueno)))) {
    rechazar_presentacion(conexion, protocolo::MotivoPresentacion::codigo_incorrecto);
    avisar(Evento::codigo_incorrecto, conexion.origen);
    falla(conexion.origen);
    return;
  }
  const bool nuevo = yo == registrados_.end() && !reclama;
  if (nuevo && !conexion.invitacion && config_red_.solo_con_invitacion) {
    rechazar_presentacion(conexion, protocolo::MotivoPresentacion::solo_con_invitacion);
    return;
  }
  if (contrasena_ && contrasena && nuevo && !(conexion.invitacion && contrasena->size() == 0)) {
    comprobar_contrasena(conexion, std::move(presentacion), std::move(*contrasena));
    return;
  }
  if (yo != registrados_.end() && yo->segundo_paso && pide_segundo_paso(yo->guardado, reclama) &&
      !conexion.segundo_paso_listo(*yo) && !comprobar_segundo_paso(conexion, *yo, presentacion)) {
    return;
  }
  if (conexion.llave && yo != registrados_.end() && presentacion.generacion < yo->generacion) {
    rechazar_presentacion(conexion, protocolo::MotivoPresentacion::llave_anulada);
    return;
  }
  if (conexion.llave && conexion.llave->con_pin && conexion.segundo_paso_hecho) {
    conexion.llave->confirmada = true;
  }
  const std::wstring comparable = nombre_para_comparar(presentacion.nombre);
  if (comparable.empty() ||
      std::any_of(registrados_.begin(), registrados_.end(), [&](const Registrado& registrado) {
        return registrado.comparable == comparable && registrado.guardado.clave != presentacion.clave;
      })) {
    rechazar_presentacion(conexion, protocolo::MotivoPresentacion::nombre_en_uso);
    return;
  }
  if (nuevo && conexion.invitacion && !conexion.invitacion_usada) {
    usar_invitacion(conexion, std::move(presentacion), contrasena_ && contrasena);
    return;
  }
  bool nueva = false;
  if (!admitir_identidad(conexion, presentacion, yo, reclama, nueva)) {
    return;
  }
  const bool primera = nueva || yo->guardado.entradas == 0;
  UsuarioGuardado actualizado = yo->guardado;
  actualizado.nombre = presentacion.nombre;
  actualizado.dueno = actualizado.dueno || reclama;
  const std::uint64_t hoy = ahora_ms();
  const bool otro_dia = nueva || hoy >= actualizado.visto_ms + kMsPorDia;
  actualizado.visto_ms = std::max(actualizado.visto_ms, hoy);
  actualizado.creado_ms = primera ? actualizado.visto_ms : actualizado.creado_ms;
  actualizado.entradas = otro_dia ? std::max(actualizado.entradas, actualizado.entradas + 1) : actualizado.entradas;
  conexion.id = proximo_id_++;
  if (!guardar_entrada(conexion.id, actualizado, presentacion.equipo, primera)) {
    if (nueva) {
      registrados_.erase(yo);
    }
    rechazar_presentacion(conexion, protocolo::MotivoPresentacion::lleno);
    return;
  }
  yo->guardado = std::move(actualizado);
  yo->comparable = comparable;
  yo->temporal = yo->temporal || conexion.temporal;
  if (reclama) {
    opciones_.codigo_dueno.reset();
  }
  const std::uint32_t generacion = std::min(presentacion.generacion, cifrado::generacion_tope(hoy));
  const bool sube = generacion > yo->generacion;
  if (sube) {
    yo->generacion = generacion;
    yo->llaves.clear();
  }
  LlaveGuardada* usada = conexion.llave ? buscar_llave(yo->llaves, conexion.llave->llave) : nullptr;
  if (conexion.llave && usada == nullptr && yo->llaves.size() < kMaximoLlavesPorUsuario) {
    yo->llaves.push_back({conexion.llave->llave});
    usada = &yo->llaves.back();
    const protocolo::AvisoDeSeguridad aviso{protocolo::Seguridad::llave_nueva, hoy, presentacion.nombre, {}};
    base_.pedir([this, aviso, clave = presentacion.clave, equipo = presentacion.equipo](Base& base) -> std::function<void()> {
      if (base.anotar(aviso) && base.guardar_aviso(clave, equipo, aviso)) {
        return {};
      }
      return [this] { avisar(Evento::error_base, red::Direccion{}); };
    });
  }
  if (usada != nullptr) {
    usada->contador = std::max(usada->contador, conexion.llave->contador);
    usada->confirmada = usada->confirmada || conexion.llave->confirmada;
  }
  if (sube || usada != nullptr) {
    guardar_llaves(*yo);
  }

  const auto ahora = Reloj::now();
  conexion.clave = presentacion.clave;
  conexion.equipo = presentacion.equipo;
  conexion.nombre = presentacion.nombre;
  conexion.comparable = comparable;
  conexion.dueno = yo->guardado.dueno;
  conexion.admin = yo->guardado.admin;
  conexion.sin_segundo_paso = pide_segundo_paso(yo->guardado) && !conexion.segundo_paso_listo(*yo);
  conexion.estado = Estado::conectada;
  if (conexion.por_relay) {
    puente_.admitida(*conexion.por_relay);
  }
  conexion.ultimo_dato = ahora;
  conexion.chat = Cubeta(opciones_.rafaga_chat, opciones_.chat_por_segundo, ahora);
  conexion.pedidos = Cubeta(opciones_.rafaga_pedidos, opciones_.pedidos_por_segundo, ahora);
  conexion.historial = Cubeta(opciones_.rafaga_historial, opciones_.historial_por_segundo, ahora);
  conexion.entrar_a_la_voz = Cubeta(opciones_.rafaga_entrar_a_la_voz, opciones_.entrar_a_la_voz_por_segundo, ahora);
  conexion.pases = Cubeta(opciones_.rafaga_pases, opciones_.pases_por_segundo, ahora);
  conexion.ensamblador.cambiar_maximo(protocolo::kMaximoCuerpo);
  conexion.ve_la_sala = !restringida(conexion);

  protocolo::Presentado presentado;
  presentado.tu_id = conexion.id;
  presentado.rol = conexion.rol();
  presentado.servidor = nombre_;
  for (const Canal& canal : canales_) {
    if (conexion.ve_la_sala) {
      presentado.canales.push_back(info_de(canal));
    } else if (canal.id == kCanalGeneral) {
      presentado.canales.push_back({canal.id, canal.nombre, canal.tipo, canal.solo_admins, 0});
    }
  }
  for (const auto& otra : conexiones_) {
    if (otra->estado == Estado::conectada && !otra->terminar && (conexion.ve_la_sala || otra.get() == &conexion)) {
      presentado.usuarios.push_back(otra->info());
    }
  }
  encolar(conexion, presentado);
  encolar(conexion, politica());
  difundir(protocolo::UsuarioEntro{conexion.info()}, conexion.id);
  proteccion_.saludo_completo(conexion.origen, ahora);
  avisar(Evento::presentada, conexion);
  if (reclama) {
    avisar(Evento::dueno_reclamado, conexion);
  }
}

void Servidor::atender_pedido(Conexion& conexion, const protocolo::Marco& marco) {
  const auto tipo = static_cast<TipoMensaje>(marco.tipo);
  if (restringida(conexion) && tipo != TipoMensaje::segundo_paso && tipo != TipoMensaje::ping &&
      protocolo::es_pedido(marco.tipo)) {
    if (conexion.pedidos.tomar(Reloj::now())) {
      negar(conexion, tipo, MotivoNegado::falta_segundo_paso);
    }
    return;
  }
  if (tipo == TipoMensaje::enviar_chat) {
    enviar_chat(conexion, marco);
    return;
  }
  if (tipo == TipoMensaje::pong) {
    atender_pong(conexion, marco);
    return;
  }
  if (!conexion.pedidos.tomar(Reloj::now()) ||
      ((tipo == TipoMensaje::pedir_historial || tipo == TipoMensaje::pedir_registro) &&
       !conexion.historial.tomar(Reloj::now()))) {
    negar(conexion, tipo, MotivoNegado::demasiado_rapido);
    return;
  }
  switch (tipo) {
    case TipoMensaje::entrar_a_canal:
      entrar_a_canal(conexion, marco);
      return;
    case TipoMensaje::silenciar:
      silenciar(conexion, marco);
      return;
    case TipoMensaje::silenciar_personas:
      silenciar_personas(conexion, marco);
      return;
    case TipoMensaje::destinos_de_susurro:
      destinos_de_susurro(conexion, marco);
      return;
    case TipoMensaje::pedir_historial:
      pedir_historial(conexion, marco);
      return;
    case TipoMensaje::crear_canal:
      crear_canal(conexion, marco);
      return;
    case TipoMensaje::cambiar_canal:
      cambiar_canal(conexion, marco);
      return;
    case TipoMensaje::mirar_canal:
      mirar_canal(conexion, marco);
      return;
    case TipoMensaje::borrar_canal:
      borrar_canal(conexion, marco);
      return;
    case TipoMensaje::nombrar_admin:
      nombrar_admin(conexion, marco);
      return;
    case TipoMensaje::liberar_nombre:
      liberar_nombre(conexion, marco);
      return;
    case TipoMensaje::cambiar_nombre_servidor:
      cambiar_nombre_servidor(conexion, marco);
      return;
    case TipoMensaje::cambiar_contrasena_servidor:
      cambiar_contrasena_servidor(conexion, marco);
      return;
    case TipoMensaje::sacar_admin_guardado:
      sacar_admin_guardado(conexion, marco);
      return;
    case TipoMensaje::pedir_registro:
      if (protocolo::leer_mensaje<protocolo::PedirRegistro>(marco.cuerpo)) {
        enviar_registro(conexion);
        return;
      }
      break;
    case TipoMensaje::segundo_paso:
      segundo_paso(conexion, marco);
      return;
    case TipoMensaje::quitar_segundo_paso:
      quitar_segundo_paso(conexion, marco);
      return;
    case TipoMensaje::permitir_segundo_paso:
      permitir_segundo_paso(conexion, marco);
      return;
    case TipoMensaje::pedir_config_seguridad:
      pedir_config_seguridad(conexion, marco);
      return;
    case TipoMensaje::cambiar_config_seguridad:
      cambiar_config_seguridad(conexion, marco);
      return;
    case TipoMensaje::pedir_pase:
      pedir_pase(conexion, marco);
      return;
    case TipoMensaje::cambiar_config_de_archivos:
      cambiar_config_de_archivos(conexion, marco);
      return;
    case TipoMensaje::pedir_config_de_archivos:
      pedir_config_de_archivos(conexion, marco);
      return;
    case TipoMensaje::crear_invitacion:
    case TipoMensaje::pedir_invitaciones:
    case TipoMensaje::anular_invitacion:
      atender_invitaciones(conexion, marco);
      return;
    case TipoMensaje::cambiar_config_de_red:
      cambiar_config_de_red(conexion, marco);
      return;
    case TipoMensaje::pedir_config_de_red:
      pedir_config_de_red(conexion, marco);
      return;
    case TipoMensaje::pedir_config_de_lista:
      pedir_config_de_lista(conexion, marco);
      return;
    case TipoMensaje::cambiar_config_de_lista:
      cambiar_config_de_lista(conexion, marco);
      return;
    case TipoMensaje::esperar_prueba_de_puerto:
      esperar_prueba_de_puerto(conexion, marco);
      return;
    case TipoMensaje::ping:
      if (const auto ping = protocolo::leer_mensaje<protocolo::Ping>(marco.cuerpo)) {
        encolar(conexion, protocolo::Pong{ping->marca});
        return;
      }
      break;
    default:
      break;
  }
  error_de_protocolo(conexion);
}

void Servidor::entrar_a_canal(Conexion& conexion, const protocolo::Marco& marco) {
  const auto pedido = protocolo::leer_mensaje<protocolo::EntrarACanal>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  if (const auto motivo = pedido->canal == 0 ? std::nullopt : puede_entrar(canales_, pedido->canal)) {
    negar(conexion, TipoMensaje::entrar_a_canal, *motivo);
    return;
  }
  if (conexion.canal == pedido->canal) {
    return;
  }
  if (pedido->canal == 0) {
    sin_voz(conexion.id);
  } else if (conexion.canal != 0) {
    voz_->mover(conexion.id, pedido->canal);
  } else if (!conexion.entrar_a_la_voz.tomar(Reloj::now())) {
    negar(conexion, TipoMensaje::entrar_a_canal, MotivoNegado::demasiado_rapido);
    return;
  } else if (const auto clave = voz_->alta(conexion.id, pedido->canal, Reloj::now(), derivar_de(*conexion.tls))) {
    voz_->silencio(conexion.id, conexion.silencio);
    voz_->silenciados(conexion.id, conexion.silenciados);
    voz_->susurros(conexion.id, conexion.susurros);
    encolar(conexion, *clave);
    if (conexion.por_relay) {
      puente_.alta_de_voz(*conexion.por_relay, clave->numero);
    }
  } else {
    negar(conexion, TipoMensaje::entrar_a_canal, MotivoNegado::lleno);
    return;
  }
  conexion.canal = pedido->canal;
  difundir(protocolo::UsuarioCambioCanal{conexion.id, conexion.canal});
}

void Servidor::silenciar(Conexion& conexion, const protocolo::Marco& marco) {
  const auto pedido = protocolo::leer_mensaje<protocolo::Silenciar>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  if (conexion.silencio == pedido->silencio) {
    return;
  }
  conexion.silencio = pedido->silencio;
  voz_->silencio(conexion.id, conexion.silencio);
  difundir(protocolo::UsuarioSilencio{conexion.id, conexion.silencio});
}

void Servidor::silenciar_personas(Conexion& conexion, const protocolo::Marco& marco) {
  auto pedido = protocolo::leer_mensaje<protocolo::SilenciarPersonas>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  conexion.silenciados = std::move(pedido->usuarios);
  voz_->silenciados(conexion.id, conexion.silenciados);
}

void Servidor::destinos_de_susurro(Conexion& conexion, const protocolo::Marco& marco) {
  auto pedido = protocolo::leer_mensaje<protocolo::DestinosDeSusurro>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  const auto motivo = pedido->canal == 0 ? std::nullopt : puede_entrar(canales_, pedido->canal);
  conexion.susurros[pedido->lugar - 1U] = motivo ? protocolo::DestinosDeSusurro{} : std::move(*pedido);
  voz_->susurros(conexion.id, conexion.susurros);
  if (motivo) {
    negar(conexion, TipoMensaje::destinos_de_susurro, *motivo);
  }
}

void Servidor::enviar_chat(Conexion& conexion, const protocolo::Marco& marco) {
  const auto pedido = protocolo::leer_mensaje<protocolo::EnviarChat>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  if (!conexion.chat.tomar(Reloj::now()) ||
      !proteccion_.puede_chatear(conexion.origen, Reloj::now())) {
    negar(conexion, TipoMensaje::enviar_chat, MotivoNegado::demasiado_rapido);
    return;
  }
  if (const auto motivo = puede_escribir(conexion.persona(), canales_, pedido->canal)) {
    negar(conexion, TipoMensaje::enviar_chat, *motivo);
    return;
  }
  Canal* canal = buscar_canal(canales_, pedido->canal);
  protocolo::MensajeChat mensaje;
  mensaje.canal = pedido->canal;
  mensaje.numero = ++canal->contador;
  mensaje.autor_id = conexion.id;
  mensaje.autor = conexion.nombre;
  mensaje.hora_ms = ahora_ms();
  mensaje.texto = pedido->texto;
  const bool guardar = retencion_ != Retencion::no_guardar;
  const bool pedido_aceptado = base_.pedir([this, mensaje, guardar](Base& base) mutable {
    const auto id = base.guardar_mensaje(mensaje.canal, mensaje.numero, mensaje.autor,
                                         mensaje.hora_ms, mensaje.texto, guardar);
    return std::function<void()>([this, mensaje, id]() mutable {
      if (id) {
        mensaje.id = *id;
        difundir_chat(mensaje);
      }
    });
  });
  if (!pedido_aceptado) {
    --canal->contador;
    negar(conexion, TipoMensaje::enviar_chat, MotivoNegado::lleno);
  } else if (!guardar) {
    mensaje.id = proximo_mensaje_sin_guardar_++;
    difundir_chat(mensaje);
  }
}

void Servidor::difundir_chat(const protocolo::MensajeChat& mensaje) {
  std::vector<std::uint8_t> marco;
  const Canal* canal = buscar_canal(canales_, mensaje.canal);
  if (canal == nullptr || !protocolo::armar_mensaje(mensaje, marco)) {
    return;
  }
  const bool texto = canal->tipo == TipoCanal::texto;
  for (auto& conexion : conexiones_) {
    if (conexion->estado != Estado::conectada || conexion->terminar || !conexion->ve_la_sala) {
      continue;
    }
    if (texto ? conexion->mirando == mensaje.canal || conexion->id == mensaje.autor_id
              : conexion->canal == mensaje.canal) {
      encolar_bytes(*conexion, marco);
    } else if (texto && std::find(conexion->novedades.begin(), conexion->novedades.end(),
                                  mensaje.canal) == conexion->novedades.end()) {
      conexion->novedades.push_back(mensaje.canal);
    }
  }
}

void Servidor::avisar_novedades() {
  const auto ahora = Reloj::now();
  for (auto& conexion : conexiones_) {
    if (conexion->novedades.empty() || ahora - conexion->ultimo_aviso < kEntreAvisos) {
      continue;
    }
    protocolo::MensajesNuevos aviso;
    for (const std::uint32_t id : conexion->novedades) {
      if (const Canal* canal = buscar_canal(canales_, id)) {
        aviso.canales.push_back(protocolo::Contador{id, canal->contador});
      }
    }
    conexion->novedades.clear();
    conexion->ultimo_aviso = ahora;
    if (!aviso.canales.empty()) {
      encolar(*conexion, aviso);
    }
  }
}

void Servidor::mirar_canal(Conexion& conexion, const protocolo::Marco& marco) {
  const auto pedido = protocolo::leer_mensaje<protocolo::MirarCanal>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  if (const auto motivo = puede_mirar(canales_, pedido->canal)) {
    negar(conexion, TipoMensaje::mirar_canal, *motivo);
    return;
  }
  conexion.mirando = pedido->canal;
  conexion.novedades.erase(
      std::remove(conexion.novedades.begin(), conexion.novedades.end(), pedido->canal),
      conexion.novedades.end());
}

void Servidor::pedir_historial(Conexion& conexion, const protocolo::Marco& marco) {
  const auto pedido = protocolo::leer_mensaje<protocolo::PedirHistorial>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  if (const auto motivo = puede_leer(conexion.persona(), canales_, pedido->canal)) {
    negar(conexion, TipoMensaje::pedir_historial, *motivo);
    return;
  }
  const std::uint32_t quien = conexion.id;
  const bool pedido_aceptado = base_.pedir([this, quien, cual = *pedido](Base& base) {
    auto historial = base.historial(cual, kMaximoHistorial);
    return std::function<void()>([this, quien, historial = std::move(historial)]() {
      Conexion* conexion = buscar_conectada(quien);
      if (conexion != nullptr && !restringida(*conexion) && !puede_leer(conexion->persona(), canales_, historial.canal)) {
        encolar(*conexion, historial);
      }
    });
  });
  if (!pedido_aceptado) {
    negar(conexion, TipoMensaje::pedir_historial, MotivoNegado::lleno);
  }
}

void Servidor::crear_canal(Conexion& conexion, const protocolo::Marco& marco) {
  const auto pedido = protocolo::leer_mensaje<protocolo::CrearCanal>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  auto motivo = puede_crear(conexion.persona(), canales_, pedido->nombre);
  if (!motivo && canales_.size() + canales_pedidos_ >= kMaximoCanales) {
    motivo = MotivoNegado::lleno;
  }
  if (motivo) {
    negar(conexion, TipoMensaje::crear_canal, *motivo);
    return;
  }
  const std::uint32_t quien = conexion.id;
  const bool pedido_aceptado = base_.pedir([this, quien, nuevo = *pedido](Base& base) {
    const auto id = base.crear_canal(nuevo.nombre, nuevo.tipo, nuevo.solo_admins);
    return std::function<void()>([this, quien, nuevo, id]() {
      --canales_pedidos_;
      if (!id) {
        if (Conexion* conexion = buscar_conectada(quien)) {
          negar(*conexion, TipoMensaje::crear_canal, MotivoNegado::nombre_en_uso);
        }
        return;
      }
      canales_.push_back(Canal{*id, nuevo.nombre, nombre_para_comparar(nuevo.nombre), nuevo.tipo,
                               nuevo.solo_admins});
      difundir(protocolo::CanalCreado{info_de(canales_.back())});
    });
  });
  if (pedido_aceptado) {
    ++canales_pedidos_;
  } else {
    negar(conexion, TipoMensaje::crear_canal, MotivoNegado::lleno);
  }
}

void Servidor::cambiar_canal(Conexion& conexion, const protocolo::Marco& marco) {
  const auto pedido = protocolo::leer_mensaje<protocolo::CambiarCanal>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  if (const auto motivo = puede_cambiar(conexion.persona(), canales_, *pedido)) {
    negar(conexion, TipoMensaje::cambiar_canal, *motivo);
    return;
  }
  const std::uint32_t quien = conexion.id;
  const bool pedido_aceptado = base_.pedir([this, quien, cambio = *pedido](Base& base) {
    const bool hecho = base.cambiar_canal(cambio.canal, cambio.nombre, cambio.solo_admins);
    return std::function<void()>([this, quien, cambio, hecho]() {
      Canal* encontrado = buscar_canal(canales_, cambio.canal);
      if (!hecho || encontrado == nullptr) {
        if (Conexion* conexion = buscar_conectada(quien)) {
          negar(*conexion, TipoMensaje::cambiar_canal, MotivoNegado::nombre_en_uso);
        }
        return;
      }
      encontrado->nombre = cambio.nombre;
      encontrado->comparable = nombre_para_comparar(cambio.nombre);
      encontrado->solo_admins = cambio.solo_admins;
      difundir(protocolo::CanalCambiado{info_de(*encontrado)});
    });
  });
  if (!pedido_aceptado) {
    negar(conexion, TipoMensaje::cambiar_canal, MotivoNegado::lleno);
  }
}

void Servidor::borrar_canal(Conexion& conexion, const protocolo::Marco& marco) {
  const auto pedido = protocolo::leer_mensaje<protocolo::BorrarCanal>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  if (const auto motivo = puede_borrar(conexion.persona(), canales_, pedido->canal)) {
    negar(conexion, TipoMensaje::borrar_canal, *motivo);
    return;
  }
  const std::uint32_t quien = conexion.id;
  const bool del_dueno = conexion.es_dueno();
  const protocolo::AvisoDeSeguridad aviso{protocolo::Seguridad::canal_borrado, ahora_ms(), conexion.nombre,
                                          buscar_canal(canales_, pedido->canal)->nombre};
  const bool pedido_aceptado =
      base_.pedir([this, quien, canal = pedido->canal, del_dueno, aviso](Base& base) {
        const bool hecho = base.borrar_canal(canal);
        const bool anotado = !hecho || base.anotar(aviso);
        return std::function<void()>([this, quien, canal, hecho, anotado, del_dueno, aviso]() {
          if (!anotado) {
            avisar(Evento::error_base, red::Direccion{});
          }
          if (!hecho) {
            if (Conexion* conexion = buscar_conectada(quien)) {
              negar(*conexion, TipoMensaje::borrar_canal, MotivoNegado::no_existe);
            }
            return;
          }
          canales_.erase(std::remove_if(canales_.begin(), canales_.end(),
                                        [canal](const Canal& c) { return c.id == canal; }),
                         canales_.end());
          for (auto& otra : conexiones_) {
            if (otra->canal == canal) {
              otra->canal = kCanalGeneral;
              voz_->mover(otra->id, kCanalGeneral);
            }
            bool sin_destino = false;
            for (auto& destino : otra->susurros) {
              sin_destino = std::exchange(destino.canal, destino.canal == canal ? 0 : destino.canal) == canal ||
                            sin_destino;
            }
            if (sin_destino) {
              voz_->susurros(otra->id, otra->susurros);
            }
          }
          difundir(protocolo::CanalBorrado{canal, kCanalGeneral});
          if (Conexion* conexion = buscar_conectada(quien)) {
            avisar(Evento::canal_borrado, *conexion);
          }
          if (!del_dueno && seguridad_.opciones[Opcion::avisos_de_admins] != 0) {
            avisar_al_dueno(aviso);
          }
        });
      });
  if (!pedido_aceptado) {
    negar(conexion, TipoMensaje::borrar_canal, MotivoNegado::lleno);
  }
}

void Servidor::nombrar_admin(Conexion& conexion, const protocolo::Marco& marco) {
  const auto pedido = protocolo::leer_mensaje<protocolo::NombrarAdmin>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  Conexion* otra = buscar_conectada(pedido->usuario);
  const auto registrado = std::find_if(registrados_.begin(), registrados_.end(), [otra](const Registrado& cual) {
    return otra != nullptr && cual.guardado.clave == otra->clave;
  });
  if (!conexion.es_dueno() || otra == nullptr || otra->dueno || registrado == registrados_.end()) {
    negar(conexion, TipoMensaje::nombrar_admin, MotivoNegado::sin_permiso);
    return;
  }
  if (otra->admin == pedido->admin) {
    return;
  }
  UsuarioGuardado cambiado = registrado->guardado;
  cambiado.admin = pedido->admin;
  if (!anotar({pedido->admin ? protocolo::Seguridad::admin_nombrado : protocolo::Seguridad::admin_quitado, ahora_ms(),
               conexion.nombre, otra->nombre},
              cambiado)) {
    negar(conexion, TipoMensaje::nombrar_admin, MotivoNegado::lleno);
    return;
  }
  registrado->guardado = std::move(cambiado);
  otra->admin = pedido->admin;
  revisar_segundo_paso(*otra);
  difundir_rol(*otra);
  avisar(pedido->admin ? Evento::admin_nombrado : Evento::admin_quitado, *otra);
}

void Servidor::liberar_nombre(Conexion& conexion, const protocolo::Marco& marco) {
  const auto pedido = protocolo::leer_mensaje<protocolo::LiberarNombre>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  const std::wstring comparable = nombre_para_comparar(pedido->nombre);
  const auto registrado = std::find_if(registrados_.begin(), registrados_.end(),
                                       [&comparable](const Registrado& cual) { return cual.comparable == comparable; });
  if (!conexion.es_dueno() || (registrado != registrados_.end() &&
                          (registrado->guardado.dueno || conectada(registrado->guardado.clave)))) {
    negar(conexion, TipoMensaje::liberar_nombre, MotivoNegado::sin_permiso);
    return;
  }
  if (registrado == registrados_.end()) {
    negar(conexion, TipoMensaje::liberar_nombre, MotivoNegado::nombre_libre);
    return;
  }
  const std::uint32_t quien = conexion.id;
  const protocolo::AvisoDeSeguridad aviso{protocolo::Seguridad::nombre_liberado, ahora_ms(), conexion.nombre,
                                          registrado->guardado.nombre};
  if (!base_.pedir([this, quien, aviso](Base& base) -> std::function<void()> {
        const bool hecho = base.liberar_nombre(aviso.detalle) && base.anotar(aviso);
        return [this, quien, aviso, hecho] {
          Conexion* conexion = buscar_conectada(quien);
          if (!hecho) {
            avisar(Evento::error_base, red::Direccion{});
          } else if (conexion != nullptr) {
            encolar(*conexion, aviso);
            avisar(Evento::nombre_liberado, *conexion);
          }
        };
      })) {
    negar(conexion, TipoMensaje::liberar_nombre, MotivoNegado::lleno);
    return;
  }
  soltar_generacion(*registrado);
  registrados_.erase(registrado);
}

std::vector<Servidor::Registrado>::iterator Servidor::registrado_de(const ClaveDeUsuario& clave) {
  return std::find_if(registrados_.begin(), registrados_.end(),
                      [&clave](const Registrado& cual) { return cual.guardado.clave == clave; });
}

std::uint32_t Servidor::generacion_suelta(const ClaveDeUsuario& clave) const {
  const auto suelta = generaciones_sueltas_.find(clave);
  return suelta == generaciones_sueltas_.end() ? 0 : suelta->second;
}

void Servidor::soltar_generacion(const Registrado& registrado) {
  if (registrado.generacion == 0 || registrado.guardado.entradas <= 1) {
    return;
  }
  std::uint32_t& suelta = generaciones_sueltas_[registrado.guardado.clave];
  suelta = std::max(suelta, registrado.generacion);
  if (generaciones_sueltas_.size() > kMaximoGeneracionesSueltas) {
    generaciones_sueltas_.erase(std::min_element(generaciones_sueltas_.begin(), generaciones_sueltas_.end(),
                                                 [](const auto& una, const auto& otra) { return una.second < otra.second; }));
  }
}

bool Servidor::pide_segundo_paso(const UsuarioGuardado& usuario, bool reclama) const {
  return pide_con(seguridad_, usuario, reclama);
}

bool Servidor::comprobar_segundo_paso(Conexion& conexion, Registrado& yo, const protocolo::Presentarse& presentacion) {
  using protocolo::MotivoPresentacion;
  SegundoPasoGuardado cambiado = *yo.segundo_paso;
  if (cambiado.fallas >= kFallasDeSegundoPaso || !presentacion.segundo_paso) {
    rechazar_presentacion(conexion, cambiado.fallas >= kFallasDeSegundoPaso ? MotivoPresentacion::segundo_paso_bloqueado
                                                                             : MotivoPresentacion::falta_segundo_paso);
    return false;
  }
  if (const std::uint16_t espera = segundos_de_espera(ip_de_tope(conexion.origen), presentacion.clave)) {
    rechazar_presentacion(conexion, MotivoPresentacion::esperar, espera);
    return false;
  }
  const auto secreto = cifrado::abrir_sellado(clave_segundo_paso_.bytes(), presentacion.clave, cambiado.sellado);
  if (!secreto) {
    avisar(Evento::no_se_pudo_comprobar, conexion.origen);
    rechazar_presentacion(conexion, MotivoPresentacion::ocupado);
    return false;
  }
  const std::uint64_t hoy = ahora_ms();
  const std::uint64_t segundos = hoy / 1000;
  const auto paso = cifrado::verificar_totp(secreto->bytes(), *presentacion.segundo_paso, segundos, cambiado.paso);
  if (!paso && cambiado.paso > 0 &&
      cifrado::verificar_totp(secreto->bytes(), *presentacion.segundo_paso, segundos, cambiado.paso - 1) ==
          cambiado.paso) {
    const std::uint64_t proximo = (cambiado.paso + 1) * cifrado::kSegundosPasoTotp;
    rechazar_presentacion(conexion, MotivoPresentacion::codigo_usado,
                          static_cast<std::uint16_t>(std::clamp<std::uint64_t>(
                              proximo > segundos ? proximo - segundos : 1, 1, 3 * cifrado::kSegundosPasoTotp)));
    return false;
  }
  if (!paso && hoy >= cambiado.desde_ms + kMsPorDia) {
    cambiado.fallas = 0;
    cambiado.desde_ms = hoy;
  }
  cambiado.fallas += paso ? 0 : 1;
  cambiado.paso = paso.value_or(cambiado.paso);
  yo.segundo_paso = cambiado;
  const std::uint16_t espera = paso ? 0 : anotar_fallo(ip_de_tope(conexion.origen), presentacion.clave);
  if (!paso) {
    falla(conexion.origen);
  }
  if (!guardar_segundo_paso(cambiado)) {
    yo.segundo_paso->fallas = paso ? yo.segundo_paso->fallas : kFallasDeSegundoPaso;
    rechazar_presentacion(conexion, MotivoPresentacion::lleno);
    return false;
  }
  if (paso) {
    esperas_por_clave_.erase(presentacion.clave);
    conexion.segundo_paso_hecho = true;
    return true;
  }
  const bool bloqueado = yo.segundo_paso->fallas >= kFallasDeSegundoPaso;
  if (bloqueado) {
    const protocolo::AvisoDeSeguridad aviso{protocolo::Seguridad::segundo_paso_bloqueado, hoy, yo.guardado.nombre, {}};
    anotar(aviso);
    avisar_al_dueno(aviso);
    if (!yo.guardado.dueno) {
      avisar_a(yo.guardado.clave, aviso);
    }
  }
  if (avisar_) {
    avisar_(bloqueado ? Evento::segundo_paso_bloqueado : Evento::segundo_paso_incorrecto, conexion.origen,
            yo.guardado.nombre);
  }
  rechazar_presentacion(conexion,
                        bloqueado ? MotivoPresentacion::segundo_paso_bloqueado
                                  : MotivoPresentacion::segundo_paso_incorrecto,
                        espera);
  return false;
}

void Servidor::revisar_segundo_paso(Conexion& conexion) {
  using protocolo::FaltaSegundoPaso;
  const auto yo = registrado_de(conexion.clave);
  conexion.sin_segundo_paso =
      yo != registrados_.end() && pide_segundo_paso(yo->guardado) && !conexion.segundo_paso_listo(*yo);
  if (!conexion.sin_segundo_paso) {
    conexion.ofrecido.reset();
  }
  ofrecer_segundo_paso(conexion);
  if (restringida(conexion)) {
    conexion.mirando = 0;
    conexion.novedades.clear();
  }
  if (restringida(conexion) && conexion.canal != 0) {
    sin_voz(conexion.id);
    conexion.canal = 0;
    difundir(protocolo::UsuarioCambioCanal{conexion.id, 0});
  }
  if (conexion.ve_la_sala == restringida(conexion)) {
    conexion.ve_la_sala = !conexion.ve_la_sala;
    mostrar_sala(conexion);
  }
  const FaltaSegundoPaso falta = !conexion.sin_segundo_paso ? FaltaSegundoPaso::nada
                                 : conexion.ofrecido        ? FaltaSegundoPaso::activar
                                 : yo->segundo_paso         ? FaltaSegundoPaso::volver_a_entrar
                                                            : FaltaSegundoPaso::pedir_permiso;
  if (!conexion.confianza_sabida || falta == conexion.falta) {
    return;
  }
  conexion.falta = falta;
  encolar(conexion, protocolo::EstadoSegundoPaso{falta, seguridad_.opciones[Opcion::segundo_paso] == kTodos});
  if (falta == FaltaSegundoPaso::nada) {
    pedir_avisos(conexion);
  }
}

void Servidor::revisar_y_difundir(Conexion& conexion) {
  const protocolo::Rol antes = conexion.rol();
  revisar_segundo_paso(conexion);
  if (conexion.rol() != antes) {
    difundir_rol(conexion);
  }
}

void Servidor::difundir_rol(Conexion& conexion) {
  difundir(protocolo::UsuarioRol{conexion.id, conexion.rol()});
  if (!conexion.ve_la_sala) {
    encolar(conexion, protocolo::UsuarioRol{conexion.id, conexion.rol()});
  }
}

void Servidor::mostrar_sala(Conexion& conexion) {
  for (const Canal& canal : canales_) {
    if (conexion.ve_la_sala) {
      encolar(conexion, protocolo::CanalCreado{info_de(canal)});
    } else if (canal.id != kCanalGeneral) {
      encolar(conexion, protocolo::CanalBorrado{canal.id, kCanalGeneral});
    }
  }
  for (const auto& otra : conexiones_) {
    if (otra->estado != Estado::conectada || otra->terminar || otra.get() == &conexion) {
      continue;
    }
    if (conexion.ve_la_sala) {
      encolar(conexion, protocolo::UsuarioEntro{otra->info()});
    } else {
      encolar(conexion, protocolo::UsuarioSalio{otra->id});
    }
  }
}

bool Servidor::restringida(const Conexion& conexion) const {
  return conexion.sin_segundo_paso && seguridad_.opciones[Opcion::segundo_paso] == kTodos;
}

void Servidor::confirmar_llave(Conexion& conexion) {
  const auto yo = registrado_de(conexion.clave);
  LlaveGuardada* guardada = conexion.llave && conexion.llave->con_pin && yo != registrados_.end()
                                ? buscar_llave(yo->llaves, conexion.llave->llave)
                                : nullptr;
  if (guardada == nullptr) {
    return;
  }
  conexion.llave->confirmada = true;
  if (!std::exchange(guardada->confirmada, true)) {
    guardar_llaves(*yo);
  }
}

void Servidor::guardar_llaves(const Registrado& registrado) {
  if (!base_.pedir([this, suyas = LlavesDeUsuario{registrado.guardado.clave, registrado.generacion, registrado.llaves}](
                       Base& base) -> std::function<void()> {
        if (base.guardar_llaves(suyas)) {
          return {};
        }
        return [this] { avisar(Evento::error_base, red::Direccion{}); };
      })) {
    avisar(Evento::error_base, red::Direccion{});
  }
}

void Servidor::pedir_avisos(const Conexion& conexion) {
  base_.pedir([this, id = conexion.id, clave = conexion.clave, equipo = conexion.equipo](Base& base) {
    return std::function<void()>([this, id, pendientes = base.avisos_para(clave, equipo)] {
      if (Conexion* conexion = buscar_conectada(id)) {
        entregar_avisos(*conexion, pendientes);
      }
    });
  });
}

void Servidor::entregar_avisos(Conexion& conexion, const AvisosPendientes& pendientes) {
  if (conexion.sin_segundo_paso || pendientes.lista.empty()) {
    return;
  }
  for (const auto& aviso : pendientes.lista) {
    encolar(conexion, aviso);
  }
  base_.pedir([clave = conexion.clave, equipo = conexion.equipo, hasta = pendientes.hasta](Base& base) {
    base.entregados(clave, equipo, hasta);
    return std::function<void()>();
  });
}

void Servidor::permitir_segundo_paso(Conexion& conexion, const protocolo::Marco& marco) {
  const auto pedido = protocolo::leer_mensaje<protocolo::PermitirSegundoPaso>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  Conexion* otra = buscar_conectada(pedido->usuario);
  if (!conexion.es_dueno() || otra == nullptr || es_equipo_trivial(otra->equipo)) {
    negar(conexion, TipoMensaje::permitir_segundo_paso,
          conexion.es_dueno() && otra == nullptr ? MotivoNegado::no_existe : MotivoNegado::sin_permiso);
    return;
  }
  if (!base_.pedir([this, clave = otra->clave, equipo = otra->equipo](Base& base) -> std::function<void()> {
        if (base.confiar_equipos(clave, equipo)) {
          return {};
        }
        return [this] { avisar(Evento::error_base, red::Direccion{}); };
      })) {
    negar(conexion, TipoMensaje::permitir_segundo_paso, MotivoNegado::lleno);
    return;
  }
  otra->puede_configurar = true;
  confirmar_llave(*otra);
  revisar_y_difundir(*otra);
  avisar(Evento::segundo_paso_permitido, *otra);
}

void Servidor::ofrecer_segundo_paso(Conexion& conexion) {
  const auto yo = registrado_de(conexion.clave);
  if (!conexion.sin_segundo_paso || !conexion.puede_configurar || conexion.ofrecido || yo == registrados_.end() ||
      yo->segundo_paso) {
    return;
  }
  conexion.ofrecido = cifrado::secreto_totp_nuevo();
  protocolo::ConfigurarSegundoPaso oferta;
  std::vector<std::uint8_t> marco;
  if (conexion.ofrecido) {
    std::copy(conexion.ofrecido->bytes().begin(), conexion.ofrecido->bytes().end(), oferta.secreto.begin());
    if (protocolo::armar_mensaje(oferta, marco)) {
      encolar_bytes(conexion, marco);
    }
  }
  cifrado::borrar(marco);
}

bool Servidor::guardar_segundo_paso(const SegundoPasoGuardado& guardado) {
  return base_.pedir([this, guardado](Base& base) -> std::function<void()> {
    if (base.guardar_segundo_paso(guardado)) {
      return {};
    }
    return [this, clave = guardado.clave] {
      avisar(Evento::error_base, red::Direccion{});
      const auto yo = registrado_de(clave);
      if (yo != registrados_.end() && yo->segundo_paso) {
        yo->segundo_paso->fallas = kFallasDeSegundoPaso;
      }
    };
  });
}

void Servidor::segundo_paso(Conexion& conexion, const protocolo::Marco& marco) {
  const auto pedido = protocolo::leer_mensaje<protocolo::SegundoPaso>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  const auto yo = registrado_de(conexion.clave);
  if (!conexion.ofrecido || yo == registrados_.end() || yo->segundo_paso) {
    negar(conexion, TipoMensaje::segundo_paso, MotivoNegado::sin_permiso);
    return;
  }
  const auto paso = cifrado::verificar_totp(conexion.ofrecido->bytes(), pedido->codigo, ahora_ms() / 1000, 0);
  if (!paso) {
    negar(conexion, TipoMensaje::segundo_paso, MotivoNegado::codigo_incorrecto);
    return;
  }
  auto sellado = cifrado::sellar(clave_segundo_paso_.bytes(), conexion.clave, conexion.ofrecido->bytes());
  const SegundoPasoGuardado nuevo{conexion.clave, sellado.value_or(std::vector<std::uint8_t>()), *paso, 0, 0};
  const protocolo::AvisoDeSeguridad aviso{protocolo::Seguridad::segundo_paso_configurado, ahora_ms(), conexion.nombre,
                                          {}};
  if (!sellado || !base_.pedir([this, nuevo, aviso](Base& base) -> std::function<void()> {
        if (base.guardar_segundo_paso(nuevo) && base.anotar(aviso)) {
          return {};
        }
        return [this] { avisar(Evento::error_base, red::Direccion{}); };
      })) {
    negar(conexion, TipoMensaje::segundo_paso, MotivoNegado::lleno);
    return;
  }
  yo->segundo_paso = nuevo;
  conexion.ofrecido.reset();
  conexion.segundo_paso_hecho = true;
  revisar_segundo_paso(conexion);
  encolar(conexion, aviso);
  difundir_rol(conexion);
  avisar(Evento::segundo_paso_configurado, conexion);
}

void Servidor::quitar_segundo_paso(Conexion& conexion, const protocolo::Marco& marco) {
  const auto pedido = protocolo::leer_mensaje<protocolo::QuitarSegundoPaso>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  const std::wstring comparable = nombre_para_comparar(pedido->nombre);
  const auto registrado = std::find_if(registrados_.begin(), registrados_.end(),
                                       [&comparable](const Registrado& cual) { return cual.comparable == comparable; });
  if (!conexion.es_dueno()) {
    negar(conexion, TipoMensaje::quitar_segundo_paso, MotivoNegado::sin_permiso);
    return;
  }
  if (registrado == registrados_.end() ||
      (!registrado->segundo_paso && std::none_of(registrado->llaves.begin(), registrado->llaves.end(),
                                                 [](const LlaveGuardada& llave) { return llave.confirmada; }))) {
    negar(conexion, TipoMensaje::quitar_segundo_paso, MotivoNegado::no_existe);
    return;
  }
  const std::uint32_t quien = conexion.id;
  const protocolo::AvisoDeSeguridad aviso{protocolo::Seguridad::segundo_paso_quitado, ahora_ms(), conexion.nombre,
                                          registrado->guardado.nombre};
  if (!base_.pedir([this, quien, aviso, clave = registrado->guardado.clave](Base& base) -> std::function<void()> {
        const bool hecho = base.quitar_segundo_paso(clave) && base.anotar(aviso);
        return [this, quien, aviso, hecho] {
          Conexion* conexion = buscar_conectada(quien);
          if (!hecho) {
            avisar(Evento::error_base, red::Direccion{});
          } else if (conexion != nullptr) {
            encolar(*conexion, aviso);
          }
        };
      })) {
    negar(conexion, TipoMensaje::quitar_segundo_paso, MotivoNegado::lleno);
    return;
  }
  registrado->segundo_paso.reset();
  for (auto& llave : registrado->llaves) {
    llave.confirmada = false;
  }
  avisar(Evento::segundo_paso_quitado, conexion);
  for (auto& otra : conexiones_) {
    if (otra->estado == Estado::conectada && !otra->terminar && otra->clave == registrado->guardado.clave) {
      if (otra->llave) {
        otra->llave->confirmada = false;
      }
      revisar_segundo_paso(*otra);
      difundir_rol(*otra);
    }
  }
}

void Servidor::pedir_config_seguridad(Conexion& conexion, const protocolo::Marco& marco) {
  if (!protocolo::leer_mensaje<protocolo::PedirConfigSeguridad>(marco.cuerpo)) {
    error_de_protocolo(conexion);
    return;
  }
  if (!conexion.es_dueno()) {
    negar(conexion, TipoMensaje::pedir_config_seguridad, MotivoNegado::sin_permiso);
    return;
  }
  encolar(conexion, protocolo::ConfigSeguridad{seguridad_, opciones_.en_xp});
}

void Servidor::cambiar_config_seguridad(Conexion& conexion, const protocolo::Marco& marco) {
  const auto pedido = protocolo::leer_mensaje<protocolo::CambiarConfigSeguridad>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  if (!conexion.es_dueno()) {
    negar(conexion, TipoMensaje::cambiar_config_seguridad, MotivoNegado::sin_permiso);
    return;
  }
  const auto yo = registrado_de(conexion.clave);
  if (yo != registrados_.end() && pide_con(pedido->seguridad, yo->guardado, false) &&
      !conexion.segundo_paso_listo(*yo) && !conexion.puede_configurar) {
    negar(conexion, TipoMensaje::cambiar_config_seguridad, MotivoNegado::sin_permiso);
    return;
  }
  const std::uint32_t quien = conexion.id;
  const std::uint64_t version = version_config_ + 1;
  const protocolo::AvisoDeSeguridad aviso{protocolo::Seguridad::config_cambiada, ahora_ms(), conexion.nombre, {}};
  const auto trabajo = [this, quien, version, aviso, origen = conexion.origen,
                        pedida = pedido->seguridad](Base& base) -> std::function<void()> {
    const bool convertido = aplicar_en_la_base(base, pedida);
    const Seguridad real = como_quedo(base, pedida);
    const bool hecho = convertido && base.guardar_seguridad(real) && base.anotar(aviso);
    return [this, quien, version, real, hecho, origen, nombre = aviso.quien, retencion = base.retencion(),
            cifra = base.historial_cifrado()] {
      Conexion* conexion = buscar_conectada(quien);
      if (!hecho) {
        avisar(Evento::error_base, red::Direccion{});
        if (conexion != nullptr) {
          negar(*conexion, TipoMensaje::cambiar_config_seguridad, MotivoNegado::lleno);
        }
      }
      if (version != version_config_) {
        return;
      }
      retencion_ = retencion;
      historial_cifrado_ = cifra;
      if (hecho) {
        aplicar_seguridad(real);
        if (avisar_) {
          avisar_(Evento::config_cambiada, origen, nombre);
        }
      }
      if (maximo_en_xp()) {
        avisar(Evento::maximo_en_xp, red::Direccion{});
      }
      for (auto& otra : conexiones_) {
        if (otra->estado == Estado::conectada && !otra->terminar && otra->es_dueno()) {
          encolar(*otra, protocolo::ConfigSeguridad{seguridad_, opciones_.en_xp});
        }
      }
    };
  };
  if (!base_.pedir(trabajo, true)) {
    negar(conexion, TipoMensaje::cambiar_config_seguridad, MotivoNegado::lleno);
    return;
  }
  version_config_ = version;
  if (pedido->seguridad.opciones[Opcion::sin_historial] != 0) {
    retencion_ = Retencion::no_guardar;
  }
}

void Servidor::aplicar_seguridad(const Seguridad& nueva) {
  const bool fija_antes = seguridad_.opciones[Opcion::voz_fija] != 0;
  const bool fija = nueva.opciones[Opcion::voz_fija] != 0;
  const bool renovar_voz = fija != fija_antes || nueva.opciones[Opcion::algoritmo] != seguridad_.opciones[Opcion::algoritmo];
  seguridad_ = nueva;
  opciones_.protocolo.programa_minimo = std::max(programa_minimo_fijo_, version_minima(nueva.opciones));
  const bool rotacion_propia = opciones_.voz.rotacion != OpcionesVoz{}.rotacion;
  voz_->ajustar(rotacion_propia ? opciones_.voz.rotacion : std::chrono::seconds(segundos_de_renovacion(nueva.opciones)),
                static_cast<Algoritmo>(nueva.opciones[Opcion::algoritmo]), fija, Reloj::now());
  std::vector<std::uint32_t> con_voz;
  for (auto& conexion : conexiones_) {
    if (conexion->estado != Estado::conectada || conexion->terminar) {
      continue;
    }
    revisar_y_difundir(*conexion);
    if (conexion->canal != 0 && renovar_voz) {
      con_voz.push_back(conexion->id);
    }
  }
  renovar(con_voz);
  if (archivos_) {
    archivos_->reglas(reglas_de_archivos());
  }
  difundir(politica());
}

void Servidor::cambiar_nombre_servidor(Conexion& conexion, const protocolo::Marco& marco) {
  const auto pedido = protocolo::leer_mensaje<protocolo::CambiarNombreServidor>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  if (!conexion.es_dueno()) {
    negar(conexion, TipoMensaje::cambiar_nombre_servidor, MotivoNegado::sin_permiso);
    return;
  }
  if (pedido->nombre == nombre_) {
    return;
  }
  const std::string antes = std::exchange(nombre_, pedido->nombre);
  if (!base_.pedir([this, nombre = nombre_, publico = datos_publicos()](Base& base) -> std::function<void()> {
        if (!base.guardar_texto("nombre", nombre)) {
          return [this] { avisar(Evento::error_base, red::Direccion{}); };
        }
        if (!opciones_.archivo_publico.empty()) {
          escribir_archivo_completo(opciones_.archivo_publico, publico);
        }
        return {};
      })) {
    nombre_ = antes;
    negar(conexion, TipoMensaje::cambiar_nombre_servidor, MotivoNegado::lleno);
    return;
  }
  difundir(protocolo::NombreServidor{nombre_});
}

void Servidor::cambiar_contrasena_servidor(Conexion& conexion, const protocolo::Marco& marco) {
  auto pedido = protocolo::leer_mensaje<protocolo::CambiarContrasenaServidor>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  cifrado::Secreto nueva = sacar_contrasena(pedido->contrasena);
  if (!conexion.es_dueno()) {
    negar(conexion, TipoMensaje::cambiar_contrasena_servidor, MotivoNegado::sin_permiso);
    return;
  }
  if (!protocolo::es_contrasena_valida(cifrado::texto_de(nueva))) {
    negar(conexion, TipoMensaje::cambiar_contrasena_servidor, MotivoNegado::texto_invalido);
    return;
  }
  rehacer_contrasena_ = false;
  const std::uint64_t version = ++version_contrasena_;
  if (nueva.size() == 0) {
    guardar_hash({}, conexion.id);
    return;
  }
  conexion.marca = ++proxima_marca_;
  if (!comprobador_.arrancar() ||
      !comprobador_.pedir(
          {conexion.marca, ip_de_tope(conexion.origen), conexion.clave, Comprobado::fallo, true, false, std::nullopt, version, conexion.origen},
          ContrasenaGuardada{}, std::move(nueva))) {
    negar(conexion, TipoMensaje::cambiar_contrasena_servidor, MotivoNegado::demasiado_rapido);
  }
}

void Servidor::guardar_hash(std::string hash, std::uint32_t quien, bool rehecha) {
  if (!base_.pedir([this, hash, quien, rehecha](Base& base) -> std::function<void()> {
        const bool bien = base.guardar_texto("contrasena", hash) && base.guardar_texto("rehacer_contrasena", "");
        return [this, hash, quien, rehecha, bien] {
          Conexion* dueno = buscar_conectada(quien);
          if (!bien) {
            avisar(Evento::error_base, red::Direccion{});
            if (dueno != nullptr) {
              negar(*dueno, TipoMensaje::cambiar_contrasena_servidor, MotivoNegado::lleno);
            }
            return;
          }
          contrasena_ = hash.empty() ? std::nullopt : leer_contrasena(hash);
          if (rehecha) {
            avisar(Evento::contrasena_rehecha, red::Direccion{});
          }
          if (dueno != nullptr && dueno->es_dueno()) {
            enviar_registro(*dueno);
          }
        };
      })) {
    avisar(Evento::error_base, red::Direccion{});
  }
}

void Servidor::sacar_admin_guardado(Conexion& conexion, const protocolo::Marco& marco) {
  const auto pedido = protocolo::leer_mensaje<protocolo::SacarAdminGuardado>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  const std::wstring comparable = nombre_para_comparar(pedido->nombre);
  const auto registrado = std::find_if(registrados_.begin(), registrados_.end(),
                                       [&comparable](const Registrado& cual) { return cual.comparable == comparable; });
  if (!conexion.es_dueno()) {
    negar(conexion, TipoMensaje::sacar_admin_guardado, MotivoNegado::sin_permiso);
    return;
  }
  if (registrado == registrados_.end() || !registrado->guardado.admin || registrado->guardado.dueno) {
    negar(conexion, TipoMensaje::sacar_admin_guardado, MotivoNegado::no_existe);
    return;
  }
  UsuarioGuardado cambiado = registrado->guardado;
  cambiado.admin = false;
  if (!anotar({protocolo::Seguridad::admin_quitado, ahora_ms(), conexion.nombre, cambiado.nombre}, cambiado)) {
    negar(conexion, TipoMensaje::sacar_admin_guardado, MotivoNegado::lleno);
    return;
  }
  registrado->guardado = std::move(cambiado);
  const auto otra = std::find_if(conexiones_.begin(), conexiones_.end(), [&registrado](const auto& cual) {
    return cual->estado == Estado::conectada && !cual->terminar && cual->clave == registrado->guardado.clave;
  });
  if (otra != conexiones_.end()) {
    (*otra)->admin = false;
    revisar_segundo_paso(**otra);
    difundir_rol(**otra);
  }
  if (avisar_) {
    avisar_(Evento::admin_quitado, conexion.origen, registrado->guardado.nombre);
  }
  enviar_registro(conexion);
}

void Servidor::enviar_registro(Conexion& conexion) {
  if (!conexion.es_dueno()) {
    negar(conexion, TipoMensaje::pedir_registro, MotivoNegado::sin_permiso);
    return;
  }
  const std::uint32_t quien = conexion.id;
  if (!base_.pedir([this, quien](Base& base) -> std::function<void()> {
        return [this, quien, entradas = base.registro(protocolo::kMaximoFilasDelRegistro)]() mutable {
          Conexion* dueno = buscar_conectada(quien);
          if (dueno == nullptr || !dueno->es_dueno()) {
            return;
          }
          protocolo::RegistroDeSeguridad registro{contrasena_.has_value(), {}, std::move(entradas)};
          for (const Registrado& registrado : registrados_) {
            if (registrado.guardado.admin && !registrado.guardado.dueno &&
                registro.admins.size() < protocolo::kMaximoAdminsEnRegistro) {
              registro.admins.push_back({registrado.guardado.nombre, registrado.guardado.clave});
            }
          }
          encolar(*dueno, registro);
        };
      })) {
    negar(conexion, TipoMensaje::pedir_registro, MotivoNegado::lleno);
  }
}

void Servidor::avisar_al_dueno(const protocolo::AvisoDeSeguridad& aviso) {
  const auto dueno = std::find_if(registrados_.begin(), registrados_.end(),
                                  [](const Registrado& cual) { return cual.guardado.dueno; });
  if (dueno != registrados_.end()) {
    avisar_a(dueno->guardado.clave, aviso);
  }
}

void Servidor::avisar_a(const ClaveDeUsuario& clave, const protocolo::AvisoDeSeguridad& aviso) {
  bool avisado = false;
  for (auto& conexion : conexiones_) {
    if (conexion->estado == Estado::conectada && !conexion->terminar && conexion->clave == clave &&
        !conexion->sin_segundo_paso) {
      encolar(*conexion, aviso);
      avisado = true;
    }
  }
  if (!avisado && !base_.pedir([this, clave, aviso](Base& base) -> std::function<void()> {
        if (base.guardar_aviso(clave, std::nullopt, aviso)) {
          return {};
        }
        return [this] { avisar(Evento::error_base, red::Direccion{}); };
      })) {
    avisar(Evento::error_base, red::Direccion{});
  }
}

bool Servidor::anotar(const protocolo::AvisoDeSeguridad& aviso, const std::optional<UsuarioGuardado>& usuario) {
  return base_.pedir([this, aviso, usuario](Base& base) -> std::function<void()> {
    if ((!usuario || base.guardar_usuario(*usuario)) && base.anotar(aviso)) {
      return {};
    }
    return [this] { avisar(Evento::error_base, red::Direccion{}); };
  });
}

bool Servidor::guardar_entrada(std::uint32_t id, const UsuarioGuardado& usuario, const Equipo& equipo, bool nueva) {
  return base_.pedir([this, id, usuario, equipo, nueva](Base& base) -> std::function<void()> {
    const bool trivial = es_equipo_trivial(equipo);
    const auto conocido = nueva || trivial ? std::optional<bool>(false) : base.conoce_equipo(usuario.clave, equipo);
    const bool equipo_nuevo = !nueva && conocido == false;
    const protocolo::AvisoDeSeguridad aviso{nueva ? protocolo::Seguridad::entrada_nueva : protocolo::Seguridad::equipo_nuevo,
                                            usuario.visto_ms, usuario.nombre, {}};
    const bool bien = conocido && base.guardar_usuario(usuario) &&
                      base.anotar_equipo(usuario.clave, equipo, usuario.visto_ms, equipo_nuevo) &&
                      (!(nueva || equipo_nuevo) || base.anotar(aviso)) &&
                      (!equipo_nuevo || base.guardar_aviso(usuario.clave, equipo, aviso));
    const bool de_confianza = !trivial && (nueva || base.es_de_confianza(usuario.clave, equipo) == true);
    return [this, id, bien, equipo_nuevo, de_confianza, pendientes = base.avisos_para(usuario.clave, equipo)] {
      if (!bien) {
        avisar(Evento::error_base, red::Direccion{});
      }
      Conexion* conexion = buscar_conectada(id);
      if (conexion == nullptr) {
        return;
      }
      conexion->puede_configurar = de_confianza;
      conexion->confianza_sabida = true;
      if (de_confianza) {
        confirmar_llave(*conexion);
      }
      revisar_y_difundir(*conexion);
      if (equipo_nuevo) {
        avisar(Evento::equipo_nuevo, *conexion);
      }
      entregar_avisos(*conexion, pendientes);
    };
  });
}

void Servidor::error_de_protocolo(Conexion& conexion) {
  falla(conexion.origen);
  conexion.terminar = true;
}

void Servidor::negar(Conexion& conexion, TipoMensaje pedido, MotivoNegado motivo) {
  encolar(conexion, protocolo::Negado{pedido, motivo});
}

void Servidor::comprobar_contrasena(Conexion& conexion, protocolo::Presentarse presentacion,
                                    cifrado::Secreto contrasena) {
  if (contrasena.size() == 0) {
    rechazar_presentacion(conexion, protocolo::MotivoPresentacion::falta_contrasena);
    return;
  }
  if (const std::uint16_t espera = segundos_de_espera(ip_de_tope(conexion.origen), presentacion.clave)) {
    rechazar_presentacion(conexion, protocolo::MotivoPresentacion::esperar, espera);
    return;
  }
  conexion.marca = ++proxima_marca_;
  if (!comprobador_.pedir({conexion.marca, ip_de_tope(conexion.origen), presentacion.clave, Comprobado::fallo, false,
                           rehacer_contrasena_, std::nullopt, 0, conexion.origen},
                          *contrasena_, std::move(contrasena))) {
    rechazar_presentacion(conexion, protocolo::MotivoPresentacion::ocupado);
    return;
  }
  conexion.estado = Estado::comprobando;
  conexion.esperando = std::move(presentacion);
}

void Servidor::usar_invitacion(Conexion& conexion, protocolo::Presentarse presentacion, bool solo_sin_contrasena) {
  using protocolo::MotivoPresentacion;
  const bool es_codigo = conexion.invitacion->clase == protocolo::ClaseDeInvitacion::codigo_corto;
  const IpDeTope ip = ip_de_tope(conexion.origen);
  const auto ahora = Reloj::now();
  if (es_codigo && ahora >= codigos_desde_ + std::chrono::minutes(1)) {
    codigos_desde_ = ahora;
    codigos_malos_ = 0;
  }
  std::uint16_t espera = 0;
  if (es_codigo) {
    const auto segundos_espera = segundos_de_espera(ip, presentacion.clave);
    const auto segundos_faltantes =
        codigos_malos_ >= opciones_.codigos_malos_por_minuto
            ? static_cast<std::uint16_t>(
                  std::chrono::ceil<std::chrono::seconds>(codigos_desde_ + std::chrono::minutes(1) - ahora).count())
            : static_cast<std::uint16_t>(0);
    espera = std::max(segundos_espera, segundos_faltantes);
  }
  if (espera != 0) {
    rechazar_presentacion(conexion, MotivoPresentacion::esperar, espera);
    return;
  }
  const auto hmac = es_codigo ? hmac_del_codigo(clave_invitaciones_, conexion.invitacion->codigo)
                              : hmac_del_secreto(clave_invitaciones_, conexion.invitacion->secreto);
  if (!hmac) {
    rechazar_presentacion(conexion, MotivoPresentacion::invitacion_invalida);
    return;
  }
  conexion.marca = ++proxima_marca_;
  const auto origen = conexion.origen;
  if (!base_.pedir([this, marca = conexion.marca, hmac = *hmac, es_codigo, quien = presentacion.clave, ip,
                    solo_sin_contrasena, origen](Base& base) -> std::function<void()> {
        const std::uint64_t cuando = ahora_ms();
        const auto vista = solo_sin_contrasena ? base.buscar_invitacion(hmac, es_codigo, cuando) : std::nullopt;
        const bool falta = vista && !vista->sin_contrasena;
        const ResultadoDeUso resultado = falta ? ResultadoDeUso{} : base.usar_invitacion(hmac, es_codigo, quien, cuando);
        return [this, marca, es_codigo, quien, ip, falta, resultado, origen] {
          const auto devolver = [this, id = resultado.id, quien] {
            base_.pedir([this, id, quien](Base& base) -> std::function<void()> {
              base.devolver_invitacion(id, quien);
              return [this] { pedir_codigos(); };
            });
          };
          if (resultado.uso == UsoDeInvitacion::usada) {
            pedir_codigos();
          }
          std::uint16_t castigo = 0;
          if (es_codigo) {
            if (resultado.uso != UsoDeInvitacion::no_existe) {
              if (codigos_malos_ > 0) {
                --codigos_malos_;
              }
            } else {
              castigo = anotar_fallo(ip, quien);
              falla(origen);
            }
          }
          const auto encontrada = std::find_if(conexiones_.begin(), conexiones_.end(), [marca](const auto& otra) {
            return otra->estado == Estado::comprobando && otra->marca == marca && !otra->terminar && otra->esperando;
          });
          if (encontrada == conexiones_.end()) {
            if (resultado.uso == UsoDeInvitacion::usada) {
              devolver();
            }
            return;
          }
          Conexion& pidio = **encontrada;
          protocolo::Presentarse guardada = std::move(*pidio.esperando);
          pidio.esperando.reset();
          pidio.estado = Estado::presentando;
          if (resultado.uso == UsoDeInvitacion::usada) {
            pidio.invitacion_usada = true;
            pidio.temporal = resultado.temporal;
            continuar_presentacion(pidio, std::move(guardada), std::nullopt);
            if (pidio.estado != Estado::conectada) {
              devolver();
            }
            return;
          }
          rechazar_presentacion(pidio,
                                falta                                         ? MotivoPresentacion::falta_contrasena
                                : resultado.uso == UsoDeInvitacion::vencida   ? MotivoPresentacion::invitacion_vencida
                                : resultado.uso == UsoDeInvitacion::gastada   ? MotivoPresentacion::invitacion_gastada
                                : resultado.uso == UsoDeInvitacion::no_existe ? MotivoPresentacion::invitacion_invalida
                                                                              : MotivoPresentacion::ocupado,
                                castigo);
        };
      })) {
    rechazar_presentacion(conexion, MotivoPresentacion::ocupado);
    return;
  }
  if (es_codigo) {
    ++codigos_malos_;
    if (codigos_malos_ == opciones_.codigos_malos_por_minuto) {
      anotar({protocolo::Seguridad::codigos_invalidos, ahora_ms(), {}, {}});
    }
  }
  conexion.estado = Estado::comprobando;
  conexion.esperando = std::move(presentacion);
}

void Servidor::terminar_comprobaciones() {
  for (Comprobacion& hecha : comprobador_.tomar()) {
    if (hecha.cambio) {
      Conexion* dueno = nullptr;
      for (auto& conexion : conexiones_) {
        dueno = conexion->estado == Estado::conectada && !conexion->terminar && conexion->es_dueno() &&
                        conexion->marca == hecha.marca
                    ? conexion.get()
                    : dueno;
      }
      if (hecha.version != version_contrasena_) {
        continue;
      }
      if (hecha.hash) {
        guardar_hash(std::move(*hecha.hash), dueno != nullptr ? dueno->id : 0);
      } else if (dueno != nullptr) {
        negar(*dueno, TipoMensaje::cambiar_contrasena_servidor, MotivoNegado::lleno);
      }
      continue;
    }
    if (hecha.hash && rehacer_contrasena_) {
      rehacer_contrasena_ = false;
      guardar_hash(std::move(*hecha.hash), 0, true);
    }
    const auto encontrada = std::find_if(conexiones_.begin(), conexiones_.end(), [&hecha](const auto& conexion) {
      return conexion->estado == Estado::comprobando && conexion->marca == hecha.marca && !conexion->terminar &&
             conexion->esperando;
    });
    Conexion* conexion = encontrada == conexiones_.end() ? nullptr : encontrada->get();
    std::optional<protocolo::Presentarse> presentacion;
    if (conexion != nullptr) {
      presentacion = std::move(conexion->esperando);
      conexion->esperando.reset();
      conexion->estado = Estado::presentando;
    }
    const red::Direccion origen = conexion != nullptr ? conexion->origen : hecha.origen;
    switch (hecha.resultado) {
      case Comprobado::distinta: {
        const std::uint16_t espera = anotar_fallo(hecha.ip, hecha.clave);
        avisar(Evento::contrasena_incorrecta, origen);
        falla(origen);
        if (conexion != nullptr) {
          rechazar_presentacion(*conexion, protocolo::MotivoPresentacion::contrasena_incorrecta, espera);
        }
        break;
      }
      case Comprobado::fallo:
        avisar(Evento::no_se_pudo_comprobar, origen);
        if (conexion != nullptr) {
          rechazar_presentacion(*conexion, protocolo::MotivoPresentacion::ocupado);
        }
        break;
      case Comprobado::coincide:
        esperas_por_ip_.erase(hecha.ip);
        esperas_por_clave_.erase(hecha.clave);
        if (conexion != nullptr) {
          continuar_presentacion(*conexion, std::move(*presentacion), std::nullopt);
        }
        break;
    }
  }
}

std::uint16_t Servidor::segundos_de_espera(IpDeTope ip, const ClaveDeUsuario& clave) const {
  const auto ahora = Reloj::now();
  const auto falta = [ahora](const auto& esperas, const auto& llave) -> std::chrono::milliseconds {
    const auto encontrada = esperas.find(llave);
    return encontrada == esperas.end() || encontrada->second.hasta <= ahora
               ? std::chrono::milliseconds(0)
               : std::chrono::duration_cast<std::chrono::milliseconds>(encontrada->second.hasta - ahora);
  };
  const auto mayor = std::max(falta(esperas_por_ip_, ip), falta(esperas_por_clave_, clave));
  return static_cast<std::uint16_t>(std::min<std::chrono::milliseconds::rep>((mayor.count() + 999) / 1000, 65535));
}

std::uint16_t Servidor::anotar_fallo(IpDeTope ip, const ClaveDeUsuario& clave) {
  const auto ahora = Reloj::now();
  const auto anotar = [this, ahora](auto& esperas, const auto& llave) {
    for (auto vieja = esperas.begin(); vieja != esperas.end();) {
      vieja = vieja->second.hasta + opciones_.espera_maxima < ahora ? esperas.erase(vieja) : std::next(vieja);
    }
    if (esperas.size() >= kMaximoIpsAnotadas && esperas.count(llave) == 0) {
      return;
    }
    Espera& espera = esperas[llave];
    espera.fallas = std::min(espera.fallas + 1, 20);
    const auto crecida = opciones_.espera_tras_fallo * (std::int64_t{1} << (espera.fallas - 1));
    espera.hasta = ahora + std::min<std::chrono::milliseconds>(
                               crecida, std::chrono::duration_cast<std::chrono::milliseconds>(opciones_.espera_maxima));
  };
  anotar(esperas_por_ip_, ip);
  anotar(esperas_por_clave_, clave);
  return std::max<std::uint16_t>(1, segundos_de_espera(ip, clave));
}

bool Servidor::tiene_dueno() const {
  return std::any_of(registrados_.begin(), registrados_.end(),
                     [](const Registrado& registrado) { return registrado.guardado.dueno; });
}

void Servidor::rechazar_presentacion(Conexion& conexion, protocolo::MotivoPresentacion motivo,
                                     std::uint16_t espera) {
  encolar(conexion, protocolo::PresentacionRechazada{motivo, espera});
  cerrar_con_respuesta(conexion);
}

bool Servidor::admitir_identidad(Conexion& conexion, const protocolo::Presentarse& presentacion,
                                 std::vector<Registrado>::iterator& yo, bool reclama, bool& nueva) {
  const auto ahora = Reloj::now();
  if (yo == registrados_.end()) {
    if (nuevas_por_ip_.size() >= kMaximoIpsAnotadas) {
      for (auto anotada = nuevas_por_ip_.begin(); anotada != nuevas_por_ip_.end();) {
        anotada = ahora - anotada->second.first >= kVentanaDeIdentidadesNuevas ? nuevas_por_ip_.erase(anotada)
                                                                                : std::next(anotada);
      }
    }
    auto desde_la_ip = nuevas_por_ip_.find(ip_de_tope(conexion.origen));
    const bool sin_lugar_para_la_ip = desde_la_ip == nuevas_por_ip_.end() && nuevas_por_ip_.size() >= kMaximoIpsAnotadas;
    if (desde_la_ip != nuevas_por_ip_.end() && ahora - desde_la_ip->second.first >= kVentanaDeIdentidadesNuevas) {
      desde_la_ip->second = {ahora, 0};
    }
    if (ahora - nuevas_en_total_.first >= kVentanaDeIdentidadesNuevas) {
      nuevas_en_total_ = {ahora, 0};
    }
    const bool cerca_del_tope = registrados_.size() * 2 >= opciones_.maximo_identidades;
    const bool demasiadas = sin_lugar_para_la_ip ||
                            (cerca_del_tope && nuevas_en_total_.second >= opciones_.identidades_nuevas_por_hora) ||
                            (desde_la_ip != nuevas_por_ip_.end() &&
                             desde_la_ip->second.second >= opciones_.identidades_nuevas_por_ip);
    if (!reclama && demasiadas) {
      rechazar_presentacion(conexion, protocolo::MotivoPresentacion::demasiadas);
      return false;
    }
    if (registrados_.size() >= opciones_.maximo_identidades && !desalojar_una() && !reclama) {
      rechazar_presentacion(conexion, protocolo::MotivoPresentacion::lleno);
      return false;
    }
    if (!reclama) {
      ++nuevas_en_total_.second;
      ++nuevas_por_ip_.emplace(ip_de_tope(conexion.origen), std::make_pair(ahora, 0)).first->second.second;
    }
    registrados_.push_back(Registrado{UsuarioGuardado{presentacion.clave}});
    yo = std::prev(registrados_.end());
    yo->generacion = generacion_suelta(presentacion.clave);
    nueva = true;
    return true;
  }
  const auto anterior = std::find_if(conexiones_.begin(), conexiones_.end(), [&presentacion](const auto& otra) {
    return otra->estado == Estado::conectada && !otra->terminar && otra->clave == presentacion.clave;
  });
  if (anterior == conexiones_.end()) {
    return true;
  }
  if (ahora - yo->desde_reemplazos >= opciones_.ventana_de_reemplazos) {
    yo->desde_reemplazos = ahora;
    yo->reemplazos = 0;
  }
  if (yo->reemplazos >= opciones_.reemplazos_por_identidad) {
    rechazar_presentacion(conexion, protocolo::MotivoPresentacion::demasiadas);
    return false;
  }
  ++yo->reemplazos;
  desplazar(**anterior);
  return true;
}

bool Servidor::conectada(const ClaveDeUsuario& clave) const {
  return std::any_of(conexiones_.begin(), conexiones_.end(), [&clave](const auto& conexion) {
    return conexion->estado == Estado::conectada && !conexion->terminar && conexion->clave == clave;
  });
}

bool Servidor::desalojar_una() {
  const std::uint64_t ahora = ahora_ms();
  auto elegido = registrados_.end();
  for (auto registrado = registrados_.begin(); registrado != registrados_.end(); ++registrado) {
    if (se_puede_desalojar(registrado->guardado, ahora) && !conectada(registrado->guardado.clave) &&
        (elegido == registrados_.end() || registrado->guardado.visto_ms < elegido->guardado.visto_ms)) {
      elegido = registrado;
    }
  }
  if (elegido == registrados_.end() ||
      !base_.pedir([clave = elegido->guardado.clave](Base& base) -> std::function<void()> {
        base.borrar_usuarios({clave});
        return {};
      })) {
    return false;
  }
  soltar_generacion(*elegido);
  registrados_.erase(elegido);
  return true;
}

bool Servidor::guardar(const UsuarioGuardado& usuario) {
  return base_.pedir([this, usuario](Base& base) -> std::function<void()> {
    if (base.guardar_usuario(usuario)) {
      return {};
    }
    return [this] { avisar(Evento::error_base, red::Direccion{}); };
  });
}

void Servidor::anotar_salida(const ClaveDeUsuario& clave) {
  const auto registrado = std::find_if(registrados_.begin(), registrados_.end(),
                                       [&clave](const Registrado& cual) { return cual.guardado.clave == clave; });
  if (registrado == registrados_.end()) {
    return;
  }
  if (registrado->temporal && !registrado->guardado.dueno && !registrado->guardado.admin && !conectada(clave) &&
      base_.pedir([clave](Base& base) -> std::function<void()> {
        base.borrar_usuarios({clave});
        return {};
      })) {
    soltar_generacion(*registrado);
    registrados_.erase(registrado);
    return;
  }
  registrado->guardado.visto_ms = std::max(registrado->guardado.visto_ms, ahora_ms());
  guardar(registrado->guardado);
}

void Servidor::vencer_identidades() {
  const auto ahora = Reloj::now();
  if (ahora < proxima_limpieza_) {
    return;
  }
  proxima_limpieza_ = ahora + kCadaCuantoVencer;
  const std::uint64_t hoy = ahora_ms();
  const bool reloj_atrasado = std::any_of(registrados_.begin(), registrados_.end(), [hoy](const Registrado& registrado) {
    return registrado.guardado.visto_ms > hoy;
  });
  if (reloj_atrasado) {
    return;
  }
  std::set<ClaveDeUsuario> conectadas;
  for (const auto& conexion : conexiones_) {
    if (conexion->estado == Estado::conectada) {
      conectadas.insert(conexion->clave);
    }
  }
  const auto vence = [hoy, &conectadas](const Registrado& registrado) {
    return esta_vencido(registrado.guardado, hoy) && conectadas.count(registrado.guardado.clave) == 0;
  };
  std::vector<ClaveDeUsuario> vencidas;
  for (const Registrado& registrado : registrados_) {
    if (vence(registrado)) {
      vencidas.push_back(registrado.guardado.clave);
      soltar_generacion(registrado);
    }
  }
  if (vencidas.empty() || !base_.pedir([vencidas](Base& base) -> std::function<void()> {
        base.borrar_usuarios(vencidas);
        return {};
      })) {
    return;
  }
  registrados_.erase(std::remove_if(registrados_.begin(), registrados_.end(), vence), registrados_.end());
}

void Servidor::desplazar(Conexion& conexion) {
  const std::uint32_t id = conexion.id;
  if (conexion.con_archivos && archivos_) {
    archivos_->cerrar(id);
  }
  conexion.con_archivos = false;
  encolar(conexion, protocolo::Desplazado{});
  avisar(Evento::desplazada, conexion);
  cerrar_con_respuesta(conexion);
  sin_voz(id);
  difundir(protocolo::UsuarioSalio{id});
}

void Servidor::cerrar_con_respuesta(Conexion& conexion) {
  conexion.estado = Estado::cerrando;
  conexion.limite = Reloj::now() + opciones_.tiempo_para_cerrar;
}

Servidor::Conexion* Servidor::buscar_conectada(std::uint32_t id) {
  for (auto& conexion : conexiones_) {
    if (conexion->estado == Estado::conectada && !conexion->terminar && conexion->id == id) {
      return conexion.get();
    }
  }
  return nullptr;
}

template <typename Mensaje>
void Servidor::encolar(Conexion& conexion, const Mensaje& mensaje) {
  std::vector<std::uint8_t> marco;
  if (!protocolo::armar_mensaje(mensaje, marco)) {
    conexion.terminar = true;
    return;
  }
  encolar_bytes(conexion, marco);
}

template <typename Mensaje>
void Servidor::difundir(const Mensaje& mensaje, std::uint32_t excepto) {
  std::vector<std::uint8_t> marco;
  if (!protocolo::armar_mensaje(mensaje, marco)) {
    return;
  }
  for (auto& conexion : conexiones_) {
    if (conexion->estado == Estado::conectada && !conexion->terminar && conexion->ve_la_sala &&
        conexion->id != excepto) {
      encolar_bytes(*conexion, marco);
    }
  }
}

void Servidor::encolar_bytes(Conexion& conexion, const std::vector<std::uint8_t>& marco) {
  if (conexion.terminar) {
    return;
  }
  if (conexion.por_enviar() + marco.size() > opciones_.maximo_salida) {
    avisar(Evento::no_lee, conexion);
    conexion.terminar = true;
    return;
  }
  std::vector<std::uint8_t>& salida = conexion.salida;
  if (salida.size() + marco.size() > salida.capacity()) {
    std::vector<std::uint8_t> mayor;
    mayor.reserve(std::max(salida.capacity() * 2, salida.size() + marco.size()));
    mayor.assign(salida.begin(), salida.end());
    cifrado::borrar(salida);
    salida.swap(mayor);
  }
  salida.insert(salida.end(), marco.begin(), marco.end());
}

bool Servidor::enviar_pendiente(Conexion& conexion) {
  while (conexion.por_enviar() > 0 && !conexion.terminar) {
    std::size_t escritos = 0;
    const auto paso = conexion.tls->escribir(
        gsl::span<const std::uint8_t>(conexion.salida).subspan(conexion.enviado), escritos);
    if (paso == cifrado::Paso::listo) {
      conexion.enviado += escritos;
      conexion.ultimo_dato = Reloj::now();
      continue;
    }
    if (paso == cifrado::Paso::esperar_escritura) {
      conexion.quiere_escribir = true;
    } else if (paso != cifrado::Paso::esperar_lectura) {
      conexion.terminar = true;
    }
    break;
  }
  if (conexion.enviado >= 64 * 1024 || conexion.enviado * 2 >= conexion.salida.size()) {
    std::vector<std::uint8_t>& salida = conexion.salida;
    const std::size_t resto = salida.size() - conexion.enviado;
    std::copy(salida.begin() + static_cast<std::ptrdiff_t>(conexion.enviado), salida.end(), salida.begin());
    cifrado::borrar(gsl::span<std::uint8_t>(salida).subspan(resto));
    salida.resize(resto);
    conexion.enviado = 0;
  }
  if (conexion.por_enviar() > 0 || conexion.terminar) {
    return false;
  }
  if (conexion.estado == Estado::cerrando) {
    conexion.tls->cerrar();
    conexion.terminar = true;
  }
  return !conexion.terminar;
}

void Servidor::atender_pase(Conexion& conexion, const protocolo::Marco& marco) {
  const auto pedido = protocolo::leer_mensaje<protocolo::AbrirConPase>(marco.cuerpo);
  const auto ahora = Reloj::now();
  Conexion* duena = nullptr;
  for (const auto& otra : conexiones_) {
    if (pedido && archivos_ && otra->estado == Estado::conectada && !otra->terminar && otra->pase &&
        ip_de_tope(otra->origen) == ip_de_tope(conexion.origen) && ahora < otra->pase_vence && !restringida(*otra) &&
        iguales_en_tiempo_fijo(*otra->pase, pedido->pase)) {
      duena = otra.get();
    }
  }
  if (duena == nullptr) {
    avisar(Evento::pase_invalido, conexion.origen);
    falla(conexion.origen);
    conexion.terminar = true;
    return;
  }
  cifrado::borrar(*duena->pase);
  duena->pase.reset();
  duena->con_archivos = true;
  duena->permiso_enviado = permiso_de(*duena);
  conexion.id = duena->id;
  conexion.clave = duena->clave;
  conexion.estado = Estado::archivos;
  proteccion_.saludo_completo(conexion.origen, ahora);
}

void Servidor::entregar_archivos(Conexion& conexion) {
  conexion.terminar = true;
  const Conexion* duena = buscar_conectada(conexion.id);
  if (!archivos_ || duena == nullptr) {
    return;
  }
  ConexionEntregada entregada;
  entregada.control = conexion.id;
  entregada.clave = conexion.clave;
  entregada.origen = conexion.origen;
  entregada.socket = std::move(conexion.socket);
  entregada.tls = std::move(conexion.tls);
  entregada.sobrante = std::move(conexion.sobrante);
  entregada.salida.assign(conexion.salida.begin() + static_cast<std::ptrdiff_t>(conexion.enviado),
                          conexion.salida.end());
  entregada.permiso = permiso_de(*duena);
  archivos_->entregar(std::move(entregada));
}

void Servidor::pedir_pase(Conexion& conexion, const protocolo::Marco& marco) {
  if (!protocolo::leer_mensaje<protocolo::PedirPase>(marco.cuerpo)) {
    error_de_protocolo(conexion);
    return;
  }
  if (!archivos_) {
    negar(conexion, TipoMensaje::pedir_pase, MotivoNegado::sin_permiso);
    return;
  }
  if (!conexion.pases.tomar(Reloj::now())) {
    negar(conexion, TipoMensaje::pedir_pase, MotivoNegado::demasiado_rapido);
    return;
  }
  protocolo::Pase pase;
  if (cifrado::aleatorio(nullptr, pase.pase.data(), pase.pase.size()) != 0) {
    negar(conexion, TipoMensaje::pedir_pase, MotivoNegado::lleno);
    return;
  }
  if (conexion.pase) {
    cifrado::borrar(*conexion.pase);
  }
  conexion.pase = pase.pase;
  conexion.pase_vence = Reloj::now() + opciones_.pase_vence;
  encolar(conexion, pase);
}

void Servidor::cambiar_config_de_archivos(Conexion& conexion, const protocolo::Marco& marco) {
  const auto pedido = protocolo::leer_mensaje<protocolo::CambiarConfigDeArchivos>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  const auto yo = registrado_de(conexion.clave);
  if (!conexion.es_dueno() || (yo != registrados_.end() && pide_segundo_paso(yo->guardado) &&
                               !conexion.segundo_paso_listo(*yo) && !conexion.puede_configurar)) {
    negar(conexion, TipoMensaje::cambiar_config_de_archivos, MotivoNegado::sin_permiso);
    return;
  }
  const std::uint32_t quien = conexion.id;
  const protocolo::ConfigDeArchivos config = pedido->config;
  const bool pedido_aceptado = base_.pedir([this, quien, config](Base& base) -> std::function<void()> {
    const bool sin_historial = base.retencion() == Retencion::no_guardar;
    const bool hecho = base.guardar_config_de_archivos(config) &&
                       (sin_historial || base.cambiar_retencion(static_cast<Retencion>(config.retencion)));
    return [this, quien, config, hecho, retencion = base.retencion()] {
      if (!hecho) {
        avisar(Evento::error_base, red::Direccion{});
        if (Conexion* conexion = buscar_conectada(quien)) {
          negar(*conexion, TipoMensaje::cambiar_config_de_archivos, MotivoNegado::lleno);
        }
        return;
      }
      config_archivos_ = config;
      retencion_ = retencion;
      if (archivos_) {
        archivos_->reglas(reglas_de_archivos());
      }
      difundir(politica());
      for (auto& otra : conexiones_) {
        if (otra->estado == Estado::conectada && !otra->terminar && otra->es_dueno()) {
          encolar(*otra, config_de_archivos());
        }
      }
    };
  });
  if (!pedido_aceptado) {
    negar(conexion, TipoMensaje::cambiar_config_de_archivos, MotivoNegado::lleno);
  }
}

void Servidor::pedir_config_de_archivos(Conexion& conexion, const protocolo::Marco& marco) {
  if (!protocolo::leer_mensaje<protocolo::PedirConfigDeArchivos>(marco.cuerpo)) {
    error_de_protocolo(conexion);
    return;
  }
  if (!conexion.es_dueno()) {
    negar(conexion, TipoMensaje::pedir_config_de_archivos, MotivoNegado::sin_permiso);
    return;
  }
  encolar(conexion, config_de_archivos());
}

void Servidor::atender_pong(Conexion& conexion, const protocolo::Marco& marco) {
  const auto pong = protocolo::leer_mensaje<protocolo::Pong>(marco.cuerpo);
  if (!pong) {
    error_de_protocolo(conexion);
    return;
  }
  ping_contestado(conexion.ping, pong->marca, Reloj::now(),
                  std::chrono::duration_cast<std::chrono::milliseconds>(opciones_.olvidar_demora),
                  opciones_.techo_demora_ms);
}

protocolo::PoliticaDeArchivos Servidor::politica() const {
  protocolo::PoliticaDeArchivos resultado;
  resultado.tamano_maximo = archivos_ && config_archivos_.tamano < protocolo::kTamanosMaximos.size()
                               ? protocolo::kTamanosMaximos[config_archivos_.tamano]
                               : 0;
  const ReglasDeArchivos reglas = reglas_de_archivos();
  resultado.antivirus = archivos_ && reglas.antivirus && static_cast<bool>(opciones_.archivos.antivirus) &&
                        analiza(archivos_->estado_antivirus());
  resultado.si_no_se_puede = config_archivos_.si_no_se_puede;
  resultado.rechaza_comprimidos = reglas.rechaza_comprimidos;
  resultado.comparte_base = archivos_ && reglas.comparte_base;
  resultado.retencion = static_cast<std::uint8_t>(retencion_);
  return resultado;
}

protocolo::ConfigDeArchivosDelServidor Servidor::config_de_archivos() const {
  protocolo::ConfigDeArchivosDelServidor config;
  config.config = config_archivos_;
  const std::string carpeta = a_utf8(opciones_.archivos.carpeta);
  config.carpeta = carpeta.size() <= protocolo::kMaximoBytesCarpeta ? carpeta : std::string();
  const bool con_antivirus = seguridad_.opciones[Opcion::antivirus] != 0 && archivos_;
  const bool hay_antivirus = static_cast<bool>(opciones_.archivos.antivirus);
  config.antivirus = !con_antivirus  ? protocolo::EstadoAntivirus::apagado
                     : hay_antivirus ? archivos_->estado_antivirus()
                                     : protocolo::EstadoAntivirus::falta;
  const std::string_view version = antivirus::version_de_clamav();
  const bool version_valida =
      version.size() <= protocolo::kMaximoBytesVersionAntivirus && std::all_of(version.begin(), version.end(), [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '.' || c == '-' ||
               c == '_';
      });
  config.version_antivirus = con_antivirus && hay_antivirus && version_valida ? std::string(version) : std::string();
  config.fecha_base_ms = archivos_ ? archivos_->fecha_de_la_base_ms() : 0;
  config.freshclam_avisa_vieja = con_antivirus && hay_antivirus && archivos_->freshclam_avisa_vieja();
  return config;
}

ReglasDeArchivos Servidor::reglas_de_archivos() const {
  ReglasDeArchivos reglas;
  reglas.config = config_archivos_;
  reglas.cifrar = historial_cifrado_;
  reglas.antivirus = seguridad_.opciones[Opcion::antivirus] != 0;
  reglas.rechaza_comprimidos = seguridad_.opciones[Opcion::rechazar_comprimidos] != 0;
  reglas.comparte_base = reglas.antivirus && !reglas.rechaza_comprimidos && static_cast<bool>(opciones_.archivos.antivirus) &&
                         static_cast<bool>(opciones_.archivos.base_de_virus) && archivos_ &&
                         analiza(archivos_->estado_antivirus());
  return reglas;
}

PermisoDeArchivos Servidor::permiso_de(const Conexion& conexion) const {
  const auto yo = std::find_if(registrados_.begin(), registrados_.end(),
                               [&conexion](const Registrado& cual) { return cual.guardado.clave == conexion.clave; });
  return PermisoDeArchivos{conexion.persona(), restringida(conexion),
                           yo == registrados_.end() ? 0 : yo->guardado.creado_ms};
}

void Servidor::atender_archivos() {
  if (!archivos_) {
    return;
  }
  for (const NovedadDeArchivos& novedad : archivos_->novedades()) {
    if (const auto* listo = std::get_if<ParaPublicar>(&novedad)) {
      publicar_archivo(*listo);
    } else if (const auto* estado = std::get_if<EstadoParaElAutor>(&novedad)) {
      for (auto& conexion : conexiones_) {
        if (conexion->estado == Estado::conectada && !conexion->terminar && conexion->clave == estado->autor) {
          encolar(*conexion, estado->estado);
        }
      }
    } else if (const auto* bloqueo = std::get_if<AvisoDeBloqueo>(&novedad)) {
      avisar_bloqueo(*bloqueo);
    } else if (const auto* cerrados = std::get_if<ArchivosCerrados>(&novedad)) {
      if (Conexion* conexion = buscar_conectada(cerrados->control)) {
        conexion->con_archivos = false;
        conexion->permiso_enviado.reset();
      }
    } else if (const auto* base = std::get_if<BaseDeVirusRevisada>(&novedad)) {
      using antivirus::Actualizacion;
      const bool bien = base->resultado == Actualizacion::al_dia || base->resultado == Actualizacion::actualizada;
      if (avisar_) {
        avisar_(bien                                         ? Evento::base_actualizada
                : base->resultado == Actualizacion::sin_caja ? Evento::base_sin_caja
                                                             : Evento::base_no_actualizada,
                red::Direccion{}, base->detalle);
      }
    }
  }
}

void Servidor::publicar_archivo(const ParaPublicar& listo) {
  const auto yo = registrado_de(listo.autor);
  Canal* canal = buscar_canal(canales_, listo.canal);
  if (yo == registrados_.end() || canal == nullptr ||
      (canal->solo_admins && !yo->guardado.dueno && !yo->guardado.admin)) {
    archivos_->publicado(listo.id, false);
    return;
  }
  protocolo::MensajeChat mensaje;
  mensaje.canal = listo.canal;
  mensaje.numero = ++canal->contador;
  mensaje.autor = yo->guardado.nombre;
  mensaje.hora_ms = ahora_ms();
  mensaje.adjunto = listo.adjunto;
  for (const auto& conexion : conexiones_) {
    if (conexion->estado == Estado::conectada && !conexion->terminar && conexion->clave == listo.autor) {
      mensaje.autor_id = conexion->id;
    }
  }
  const protocolo::IdArchivo id = listo.id;
  const auto estado = static_cast<protocolo::EstadoArchivo>(listo.adjunto.marca);
  const bool pedido_aceptado = base_.pedir([this, mensaje, id, estado](Base& base) mutable {
    const auto guardado = base.publicar_archivo(id, estado, mensaje.numero, mensaje.autor, mensaje.hora_ms);
    return std::function<void()>([this, mensaje, id, guardado]() mutable {
      if (archivos_) {
        archivos_->publicado(id, guardado.has_value());
      }
      if (guardado) {
        mensaje.id = *guardado;
        difundir_chat(mensaje);
      }
    });
  });
  if (!pedido_aceptado) {
    --canal->contador;
    archivos_->publicado(id, false);
  }
}

void Servidor::avisar_bloqueo(const AvisoDeBloqueo& bloqueo) {
  const auto yo = registrado_de(bloqueo.autor);
  const std::string quien = yo != registrados_.end() ? yo->guardado.nombre : std::string();
  const protocolo::AvisoDeSeguridad aviso{protocolo::Seguridad::archivo_bloqueado, ahora_ms(), quien,
                                          es_nombre_valido(bloqueo.detalle) ? bloqueo.detalle : std::string()};
  anotar(aviso);
  for (const Registrado& registrado : registrados_) {
    if (registrado.guardado.dueno || registrado.guardado.admin) {
      avisar_a(registrado.guardado.clave, aviso);
    }
  }
  if (avisar_) {
    avisar_(Evento::archivo_bloqueado, red::Direccion{}, quien);
  }
}

void Servidor::sincronizar_archivos() {
  if (!archivos_) {
    return;
  }
  if (!mismos_canales(canales_, canales_enviados_)) {
    canales_enviados_ = canales_;
    archivos_->canales(canales_);
  }
  archivos_->en_la_voz(std::any_of(conexiones_.begin(), conexiones_.end(), [](const std::unique_ptr<Conexion>& conexion) {
    return conexion->estado == Estado::conectada && !conexion->terminar && conexion->canal != 0;
  }));
  for (auto& conexion : conexiones_) {
    if (conexion->estado != Estado::conectada || conexion->terminar || !conexion->con_archivos) {
      continue;
    }
    const PermisoDeArchivos permiso = permiso_de(*conexion);
    if (!conexion->permiso_enviado || !(*conexion->permiso_enviado == permiso)) {
      conexion->permiso_enviado = permiso;
      archivos_->permiso(conexion->id, permiso);
    }
  }
}

void Servidor::revisar_antivirus() {
  if (!archivos_) {
    return;
  }
  const auto estado = archivos_->estado_antivirus();
  const auto fecha = archivos_->fecha_de_la_base_ms();
  const auto vieja = archivos_->freshclam_avisa_vieja();
  if (estado == estado_enviado_ && fecha == fecha_enviada_ && vieja == vieja_enviada_) {
    return;
  }
  estado_enviado_ = estado;
  fecha_enviada_ = fecha;
  vieja_enviada_ = vieja;
  archivos_->reglas(reglas_de_archivos());
  difundir(politica());
  for (const auto& conexion : conexiones_) {
    if (conexion->estado == Estado::conectada && !conexion->terminar && conexion->es_dueno()) {
      encolar(*conexion, config_de_archivos());
    }
  }
}

void Servidor::medir_freno() {
  const auto ahora = Reloj::now();
  if (!archivos_ || ahora < proximo_freno_) {
    return;
  }
  proximo_freno_ = ahora + opciones_.cada_cuanto_freno;
  const bool pasan = archivos_->pasan_archivos();
  if (!pasan && !freno_activo_) {
    return;
  }
  freno_activo_ = pasan;
  std::vector<std::pair<IpDeTope, std::uint32_t>> demoras;
  for (auto& conexion : conexiones_) {
    if (conexion->estado != Estado::conectada || conexion->terminar || conexion->canal == 0) {
      conexion->ping.pendiente = false;
      continue;
    }
    if (const auto demora =
            demora_de_la_vuelta(conexion->ping, ahora, opciones_.techo_demora_ms, opciones_.pings_sin_respuesta)) {
      demoras.emplace_back(ip_de_tope(conexion->origen), *demora);
    }
    if (!pasan) {
      continue;
    }
    std::uint64_t marca = 0;
    if (cifrado::aleatorio(nullptr, reinterpret_cast<unsigned char*>(&marca), sizeof(marca)) != 0) {
      continue;
    }
    conexion->ping.marca = marca;
    conexion->ping.enviado = ahora;
    conexion->ping.pendiente = true;
    encolar(*conexion, protocolo::Ping{marca});
  }
  archivos_->demora(pasan ? demora_por_ip(std::move(demoras), opciones_.percentil_demora) : 0);
}

DatosParaRedLocal Servidor::datos_para_red_local() const {
  DatosParaRedLocal datos;
  datos.huella = identidad_.huella().bytes();
  datos.puerto = puerto_;
  const auto personas = std::count_if(conexiones_.begin(), conexiones_.end(), [](const auto& conexion) {
    return conexion->estado == Estado::conectada && !conexion->terminar;
  });
  datos.personas = static_cast<std::uint16_t>(std::min<std::size_t>(static_cast<std::size_t>(personas), 0xFFFF));
  datos.tope = static_cast<std::uint16_t>(std::min<std::size_t>(opciones_.conexiones_maximas, 0xFFFF));
  datos.con_contrasena = contrasena_.has_value();
  datos.solo_con_invitacion = config_red_.solo_con_invitacion;
  datos.nombre = nombre_;
  return datos;
}

DatosParaLista Servidor::datos_para_lista() const {
  const auto local = datos_para_red_local();
  DatosParaLista datos;
  datos.nombre = local.nombre;
  datos.puerto = local.puerto;
  datos.personas = local.personas;
  datos.tope = local.tope;
  datos.con_contrasena = local.con_contrasena;
  datos.solo_con_invitacion = local.solo_con_invitacion;
  datos.nivel = seguridad_.nivel;
  for (const auto& canal : canales_) {
    if (canal.tipo != protocolo::TipoCanal::voz || canal.solo_admins ||
        datos.canales.size() >= protocolo::kMaximoCanalesEnFicha) {
      continue;
    }
    const auto personas = std::count_if(conexiones_.begin(), conexiones_.end(), [&canal](const auto& conexion) {
      return conexion->estado == Estado::conectada && !conexion->terminar && conexion->canal == canal.id;
    });
    datos.canales.push_back(protocolo::CanalDeFicha{
        canal.nombre, static_cast<std::uint16_t>(std::min<std::size_t>(static_cast<std::size_t>(personas), 0xFFFF))});
  }
  return datos;
}

void Servidor::atender_invitaciones(Conexion& conexion, const protocolo::Marco& marco) {
  const auto tipo = static_cast<TipoMensaje>(marco.tipo);
  const auto crear = tipo == TipoMensaje::crear_invitacion
                         ? protocolo::leer_mensaje<protocolo::CrearInvitacion>(marco.cuerpo)
                         : std::nullopt;
  const auto anular = tipo == TipoMensaje::anular_invitacion
                          ? protocolo::leer_mensaje<protocolo::AnularInvitacion>(marco.cuerpo)
                          : std::nullopt;
  if (!crear && !anular &&
      (tipo != TipoMensaje::pedir_invitaciones || !protocolo::leer_mensaje<protocolo::PedirInvitaciones>(marco.cuerpo))) {
    error_de_protocolo(conexion);
    return;
  }
  if (!conexion.persona().manda()) {
    negar(conexion, tipo, MotivoNegado::sin_permiso);
    return;
  }
  const std::uint64_t ahora = ahora_ms();
  auto creada = std::make_shared<protocolo::InvitacionCreada>();
  std::optional<InvitacionNueva> nueva;
  if (crear) {
    const auto& opciones = crear->opciones;
    if (!protocolo::es_opciones_de_invitacion_validas(opciones) ||
        (seguridad_.opciones[Opcion::invitaciones_de_un_uso] != 0 &&
         (usos_maximos_de(opciones) != 1 || vence_ms_de(opciones, ahora) == 0))) {
      negar(conexion, tipo, MotivoNegado::invitacion_invalida);
      return;
    }
    std::array<std::uint8_t, 5> azar{};
    const auto codigo = cifrado::aleatorio(nullptr, creada->secreto.data(), creada->secreto.size()) == 0 &&
                                cifrado::aleatorio(nullptr, azar.data(), azar.size()) == 0
                            ? protocolo::leer_codigo_corto(cifrado::a_base32(azar, false))
                            : std::nullopt;
    cifrado::borrar(azar);
    nueva = codigo ? invitacion_nueva(clave_invitaciones_, creada->secreto, *codigo, opciones, conexion.clave, ahora)
                   : std::nullopt;
    if (!nueva) {
      negar(conexion, tipo, MotivoNegado::lleno);
      return;
    }
    creada->codigo = *codigo;
    creada->vence_ms = nueva->vence_ms;
    if (!config_red_.ocultar_ip) {
      if (ip_del_modem_) {
        red::Direccion directa = *ip_del_modem_;
        directa.puerto = puerto_;
        creada->caminos.directos.push_back(
            {directa.familia == red::Familia::ipv6 ? protocolo::TipoDeCamino::ipv6 : protocolo::TipoDeCamino::ipv4,
             directa, {}});
      }
      for (const auto& direccion : protocolo::direcciones_para_invitar(red::placas(), puerto_)) {
        const auto& directos = creada->caminos.directos;
        const bool repetida = std::any_of(directos.begin(), directos.end(), [&direccion](const protocolo::Camino& camino) {
          return red::normalizada(camino.direccion) == red::normalizada(direccion);
        });
        if (!repetida && directos.size() < protocolo::kMaximoCaminosDirectos) {
          creada->caminos.directos.push_back(
              {direccion.familia == red::Familia::ipv6 ? protocolo::TipoDeCamino::ipv6 : protocolo::TipoDeCamino::ipv4,
               direccion, {}});
        }
      }
    }
    if (config_red_.usar_relay && !config_red_.relays.empty()) {
      creada->caminos.relay = config_red_.relays.front();
    }
  }
  const std::uint32_t quitar = anular ? anular->id : 0;
  if (!base_.pedir([this, id = conexion.id, quien = conexion.nombre, tipo, ahora, nueva, quitar, creada,
                    config = config_red_, huella = identidad_.huella().bytes()](Base& base) -> std::function<void()> {
        base.borrar_invitaciones_vencidas(ahora);
        auto lista = nueva;
        if (lista) {
          sumar_huella_lenta(*lista, creada->codigo, config, huella);
        }
        const auto creado = lista ? base.crear_invitacion(*lista, ahora) : std::nullopt;
        if (lista && lista->huella_lenta) {
          cifrado::borrar(*lista->huella_lenta);
        }
        const bool anulada = quitar != 0 && base.anular_invitacion(quitar, ahora);
        if (creado || anulada) {
          base.anotar({creado ? protocolo::Seguridad::invitacion_creada : protocolo::Seguridad::invitacion_anulada, ahora,
                       quien, {}});
        }
        return [this, id, tipo, nueva, quitar, creada, creado, anulada, guardadas = base.invitaciones(ahora)] {
          if (creado || anulada) {
            pedir_codigos();
          }
          Conexion* pidio = buscar_conectada(id);
          if (pidio == nullptr) {
            return;
          }
          if (nueva || (quitar != 0 && !anulada)) {
            if (creado) {
              creada->id = *creado;
              encolar(*pidio, *creada);
            } else {
              negar(*pidio, tipo, nueva ? MotivoNegado::demasiadas_invitaciones : MotivoNegado::no_existe);
            }
            return;
          }
          const auto nombre_de = [this](const ClaveDeUsuario& clave) {
            const auto registrado = registrado_de(clave);
            return registrado == registrados_.end() ? std::string() : registrado->guardado.nombre;
          };
          protocolo::ListaDeInvitaciones lista;
          for (const auto& guardada : guardadas) {
            lista.lista.push_back({guardada.id, nombre_de(guardada.creador),
                                   guardada.usada_por ? nombre_de(*guardada.usada_por) : std::string(),
                                   guardada.creada_ms, guardada.vence_ms, guardada.usos_maximos, guardada.usos,
                                   guardada.sin_contrasena, guardada.temporal, guardada.un_solo_uso, guardada.anulada});
          }
          encolar(*pidio, lista);
        };
      })) {
    negar(conexion, tipo, MotivoNegado::lleno);
  }
}

std::optional<std::uint32_t> Servidor::permiso_para_configurar(Conexion& conexion, TipoMensaje pedido) {
  const auto yo = registrado_de(conexion.clave);
  if (!conexion.es_dueno() || (yo != registrados_.end() && pide_segundo_paso(yo->guardado) &&
                               !conexion.segundo_paso_listo(*yo) && !conexion.puede_configurar)) {
    negar(conexion, pedido, MotivoNegado::sin_permiso);
    return std::nullopt;
  }
  return conexion.id;
}

void Servidor::avisar_config_de_red() {
  protocolo::ConfigDeRedDelServidor respuesta;
  respuesta.config = config_red_;
  respuesta.estado.relay = puente_.estado();
  respuesta.estado.upnp = estado_upnp_;
  respuesta.estado.ip_del_modem = ip_del_modem_;
  for (auto& otra : conexiones_) {
    if (otra->estado == Estado::conectada && !otra->terminar && otra->es_dueno()) {
      encolar(*otra, respuesta);
    }
  }
}

void Servidor::pedir_config_de_red(Conexion& conexion, const protocolo::Marco& marco) {
  if (!protocolo::leer_mensaje<protocolo::PedirConfigDeRed>(marco.cuerpo)) {
    error_de_protocolo(conexion);
    return;
  }
  if (!conexion.es_dueno()) {
    negar(conexion, TipoMensaje::pedir_config_de_red, MotivoNegado::sin_permiso);
    return;
  }
  protocolo::ConfigDeRedDelServidor respuesta;
  respuesta.config = config_red_;
  respuesta.estado.relay = puente_.estado();
  respuesta.estado.upnp = estado_upnp_;
  respuesta.estado.ip_del_modem = ip_del_modem_;
  encolar(conexion, respuesta);
}

void Servidor::avisar_config_de_lista() {
  const protocolo::ConfigDeListaDelServidor respuesta{config_lista_, anotaciones_.estados()};
  for (auto& otra : conexiones_) {
    if (otra->estado == Estado::conectada && !otra->terminar && otra->es_dueno()) {
      encolar(*otra, respuesta);
    }
  }
}

void Servidor::pedir_config_de_lista(Conexion& conexion, const protocolo::Marco& marco) {
  if (!protocolo::leer_mensaje<protocolo::PedirConfigDeLista>(marco.cuerpo)) {
    error_de_protocolo(conexion);
    return;
  }
  if (!conexion.es_dueno()) {
    negar(conexion, TipoMensaje::pedir_config_de_lista, MotivoNegado::sin_permiso);
    return;
  }
  encolar(conexion, protocolo::ConfigDeListaDelServidor{config_lista_, anotaciones_.estados()});
}

void Servidor::esperar_prueba_de_puerto(Conexion& conexion, const protocolo::Marco& marco) {
  const auto pedido = protocolo::leer_mensaje<protocolo::EsperarPruebaDePuerto>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  if (!conexion.es_dueno()) {
    negar(conexion, TipoMensaje::esperar_prueba_de_puerto, MotivoNegado::sin_permiso);
    return;
  }
  auto permitidas = direcciones_de_relays();
  if (pedido->origen) permitidas.push_back(*pedido->origen);
  prueba_.esperar(pedido->numero, permitidas, Reloj::now());
}

}
