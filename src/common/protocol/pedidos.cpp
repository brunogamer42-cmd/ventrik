#include "common/protocol/pedidos.h"

#include <algorithm>
#include <functional>

#include <mbedtls/platform_util.h>

#include "common/cifrado/clave.h"
#include "common/texto.h"

namespace ventrik::protocolo {
bool es_nombre_de_adjunto_valido(std::string_view nombre) {
  return !nombre.empty() && es_texto_valido(nombre, kMaximoBytesNombreArchivo) &&
         std::none_of(nombre.begin(), nombre.end(), [](char c) {
           const auto byte = static_cast<unsigned char>(c);
           return byte < 0x20 || byte == 0x7F;
         });
}

bool es_tamano_de_archivo_valido(std::uint64_t tamano) { return tamano >= 1 && tamano <= kMaximoTamanoArchivo; }

bool es_tipo_valido(TipoCanal tipo, bool solo_admins) {
  return tipo == TipoCanal::texto || (tipo == TipoCanal::voz && !solo_admins);
}

namespace {
void escribir_nombre(Escritor& escritor, const std::string& nombre) {
  if (!es_nombre_valido(nombre)) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_texto(nombre, kMaximoBytesNombre);
}

void leer_nombre(Lector& lector, std::string& nombre) {
  nombre = lector.leer_texto(kMaximoBytesNombre);
  if (lector.ok() && !es_nombre_valido(nombre)) {
    lector.marcar_error();
  }
}

void escribir_nombre_o_nada(Escritor& escritor, const std::string& nombre) {
  if (nombre.empty()) {
    escritor.escribir_texto(nombre, kMaximoBytesNombre);
    return;
  }
  escribir_nombre(escritor, nombre);
}

void leer_nombre_o_nada(Lector& lector, std::string& nombre) {
  nombre = lector.leer_texto(kMaximoBytesNombre);
  if (lector.ok() && !nombre.empty() && !es_nombre_valido(nombre)) {
    lector.marcar_error();
  }
}

void escribir_rol(Escritor& escritor, Rol rol) {
  if (rol > Rol::dueno) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u8(static_cast<std::uint8_t>(rol));
}

Rol leer_rol(Lector& lector) {
  const std::uint8_t rol = lector.leer_u8();
  if (rol > static_cast<std::uint8_t>(Rol::dueno)) {
    lector.marcar_error();
  }
  return static_cast<Rol>(rol);
}

void escribir_chat(Escritor& escritor, const std::string& texto) {
  if (!es_chat_valido(texto)) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_texto(texto, kMaximoBytesChat);
}

void leer_chat(Lector& lector, std::string& texto) {
  texto = lector.leer_texto(kMaximoBytesChat);
  if (lector.ok() && !es_chat_valido(texto)) {
    lector.marcar_error();
  }
}

template <typename Elemento, typename Escribir>
void escribir_lista(Escritor& escritor, const std::vector<Elemento>& lista, std::size_t maximo,
                    Escribir&& escribir_uno) {
  if (lista.size() > maximo) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u16(static_cast<std::uint16_t>(lista.size()));
  for (const Elemento& elemento : lista) {
    escribir_uno(elemento);
  }
}

template <typename Elemento, typename Leer>
void leer_lista(Lector& lector, std::vector<Elemento>& lista, std::size_t maximo, Leer&& leer_uno) {
  const std::size_t cantidad = lector.leer_u16();
  if (cantidad > maximo) {
    lector.marcar_error();
    return;
  }
  for (std::size_t i = 0; i < cantidad && lector.ok(); ++i) {
    Elemento elemento{};
    leer_uno(elemento);
    lista.push_back(std::move(elemento));
  }
}

void escribir_tipo(Escritor& escritor, TipoCanal tipo, bool solo_admins) {
  if (!es_tipo_valido(tipo, solo_admins)) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u8(static_cast<std::uint8_t>(tipo));
  escritor.escribir_booleano(solo_admins);
}

void leer_tipo(Lector& lector, TipoCanal& tipo, bool& solo_admins) {
  tipo = static_cast<TipoCanal>(lector.leer_u8());
  solo_admins = lector.leer_booleano();
  if (lector.ok() && !es_tipo_valido(tipo, solo_admins)) {
    lector.marcar_error();
  }
}

void escribir_canal(Escritor& escritor, const CanalInfo& canal) {
  escritor.escribir_u32(canal.id);
  escribir_nombre(escritor, canal.nombre);
  escribir_tipo(escritor, canal.tipo, canal.solo_admins);
  escritor.escribir_u32(canal.contador);
}

void leer_canal(Lector& lector, CanalInfo& canal) {
  canal.id = lector.leer_u32();
  leer_nombre(lector, canal.nombre);
  leer_tipo(lector, canal.tipo, canal.solo_admins);
  canal.contador = lector.leer_u32();
}

std::uint8_t leer_silencio(Lector& lector) {
  const std::uint8_t silencio = lector.leer_u8();
  if (!es_silencio_valido(silencio)) {
    lector.marcar_error();
  }
  return silencio;
}

void escribir_usuario(Escritor& escritor, const UsuarioInfo& usuario) {
  escritor.escribir_u32(usuario.id);
  escribir_nombre(escritor, usuario.nombre);
  escritor.escribir_u32(usuario.canal);
  escritor.escribir_u8(usuario.silencio);
  escribir_rol(escritor, usuario.rol);
}

void leer_usuario(Lector& lector, UsuarioInfo& usuario) {
  usuario.id = lector.leer_u32();
  leer_nombre(lector, usuario.nombre);
  usuario.canal = lector.leer_u32();
  usuario.silencio = leer_silencio(lector);
  usuario.rol = leer_rol(lector);
}

bool medio_valido(TipoFlujo tipo, std::uint8_t flujo, std::uint8_t nivel, std::size_t largo) {
  return tipo == TipoFlujo::voz && flujo <= kLugaresDeSusurro && nivel <= kNivelMaximo && largo > 0 && largo <= kMaximoOpus;
}

void escribir_medio(Escritor& escritor, const Medio& medio) {
  if (!medio_valido(medio.tipo, medio.flujo, medio.nivel, medio.datos.size())) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u8(static_cast<std::uint8_t>(medio.tipo));
  escritor.escribir_u8(medio.flujo);
  escritor.escribir_u16(medio.numero);
  escritor.escribir_u16(medio.tiempo);
  escritor.escribir_u8(medio.nivel);
  escritor.escribir_u16(static_cast<std::uint16_t>(medio.datos.size()));
  escritor.escribir_bytes(medio.datos);
}

void leer_medio(Lector& lector, Medio& medio) {
  medio.tipo = static_cast<TipoFlujo>(lector.leer_u8());
  medio.flujo = lector.leer_u8();
  medio.numero = lector.leer_u16();
  medio.tiempo = lector.leer_u16();
  medio.nivel = lector.leer_u8();
  const std::size_t largo = lector.leer_u16();
  if (!medio_valido(medio.tipo, medio.flujo, medio.nivel, largo)) {
    lector.marcar_error();
    return;
  }
  const auto bytes = lector.leer_bytes(largo);
  medio.datos.assign(bytes.begin(), bytes.end());
}

bool es_sentido(Sentido sentido) {
  return sentido == Sentido::viejos || sentido == Sentido::nuevos;
}

void escribir_sentido(Escritor& escritor, Sentido sentido) {
  if (!es_sentido(sentido)) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u8(static_cast<std::uint8_t>(sentido));
}

void leer_sentido(Lector& lector, Sentido& sentido) {
  sentido = static_cast<Sentido>(lector.leer_u8());
  if (lector.ok() && !es_sentido(sentido)) {
    lector.marcar_error();
  }
}

std::uint64_t antes_del_primero(Sentido sentido, std::uint64_t desde) {
  return sentido == Sentido::viejos && desde == 0 ? UINT64_MAX : desde;
}

bool sigue(Sentido sentido, std::uint64_t anterior, std::uint64_t id) {
  return sentido == Sentido::nuevos ? id > anterior : id < anterior;
}

bool son_ids_validos(const std::vector<std::uint32_t>& usuarios) {
  return (usuarios.empty() || usuarios.front() != 0) &&
         std::adjacent_find(usuarios.begin(), usuarios.end(), std::greater_equal<>()) == usuarios.end();
}

bool es_lugar_de_susurro(std::uint8_t lugar) { return lugar >= 1 && lugar <= kLugaresDeSusurro; }

void escribir_seguridad(Escritor& escritor, const ventrik::Seguridad& seguridad) {
  if (!es_valida(seguridad)) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u8(static_cast<std::uint8_t>(seguridad.nivel));
  escritor.escribir_bytes(seguridad.opciones.valores);
}

void leer_seguridad(Lector& lector, ventrik::Seguridad& seguridad) {
  seguridad.nivel = static_cast<Nivel>(lector.leer_u8());
  const auto valores = lector.leer_bytes(seguridad.opciones.valores.size());
  std::copy(valores.begin(), valores.end(), seguridad.opciones.valores.begin());
  if (lector.ok() && !es_valida(seguridad)) {
    lector.marcar_error();
  }
}

void escribir_firma(Escritor& escritor, const std::vector<std::uint8_t>& firma) {
  if (firma.empty() || firma.size() > kMaximoFirma) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u8(static_cast<std::uint8_t>(firma.size()));
  escritor.escribir_bytes(firma);
}

void leer_firma(Lector& lector, std::vector<std::uint8_t>& firma, std::size_t largo) {
  const auto bytes = lector.leer_bytes(largo);
  if (largo == 0 || largo > kMaximoFirma) {
    lector.marcar_error();
    return;
  }
  firma.assign(bytes.begin(), bytes.end());
}

void escribir_firma_de_llave(Escritor& escritor, cifrado::AlgoritmoDeLlave algoritmo,
                             const std::vector<std::uint8_t>& firma) {
  if (!cifrado::firma_de_llave_valida(algoritmo, firma.size())) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u16(static_cast<std::uint16_t>(firma.size()));
  escritor.escribir_bytes(firma);
}

void leer_firma_de_llave(Lector& lector, cifrado::AlgoritmoDeLlave algoritmo, std::vector<std::uint8_t>& firma) {
  const std::size_t largo = lector.leer_u16();
  const auto bytes = lector.leer_bytes(largo);
  if (!cifrado::firma_de_llave_valida(algoritmo, largo)) {
    lector.marcar_error();
    return;
  }
  firma.assign(bytes.begin(), bytes.end());
}

template <std::size_t N>
void leer_fijos(Lector& lector, std::array<std::uint8_t, N>& destino) {
  const auto bytes = lector.leer_bytes(N);
  std::copy(bytes.begin(), bytes.end(), destino.begin());
}

bool es_tipo_de_archivo_valido(TipoArchivo tipo) { return tipo <= kUltimoTipoArchivo; }

bool es_adjunto_valido(const Adjunto& adjunto) {
  return es_nombre_de_adjunto_valido(adjunto.nombre) && es_tamano_de_archivo_valido(adjunto.tamano) &&
         es_tipo_de_archivo_valido(adjunto.tipo);
}

void escribir_chat_o_adjunto(Escritor& escritor, const std::string& texto, const std::optional<Adjunto>& adjunto) {
  if (!es_chat_valido(texto) && !(texto.empty() && adjunto)) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_texto(texto, kMaximoBytesChat);
  escribir_adjunto(escritor, adjunto);
}

void leer_chat_o_adjunto(Lector& lector, std::string& texto, std::optional<Adjunto>& adjunto) {
  texto = lector.leer_texto(kMaximoBytesChat);
  leer_adjunto(lector, adjunto);
  if (lector.ok() && !es_chat_valido(texto) && !(texto.empty() && adjunto)) {
    lector.marcar_error();
  }
}

bool es_version_de_antivirus_valida(std::string_view version) {
  return version.size() <= kMaximoBytesVersionAntivirus &&
         std::all_of(version.begin(), version.end(), [](char c) {
           return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '.' ||
                  c == '-' || c == '_';
         });
}

bool es_politica_valida(const PoliticaDeArchivos& politica) {
  return politica.tamano_maximo <= kMaximoTamanoArchivo &&
         static_cast<std::uint8_t>(politica.si_no_se_puede) <= 1 && politica.retencion < kRetencionesConNoGuardar;
}

bool es_config_del_servidor_valida(const ConfigDeArchivosDelServidor& config) {
  return config.antivirus <= kUltimoEstadoAntivirus && es_version_de_antivirus_valida(config.version_antivirus);
}

}

bool es_pedido(std::uint16_t tipo) {
  return (tipo >= static_cast<std::uint16_t>(TipoMensaje::presentarse) &&
          tipo <= static_cast<std::uint16_t>(TipoMensaje::cambiar_contrasena_servidor)) ||
         tipo == static_cast<std::uint16_t>(TipoMensaje::permitir_segundo_paso) ||
         tipo == static_cast<std::uint16_t>(TipoMensaje::pedir_registro) ||
         tipo == static_cast<std::uint16_t>(TipoMensaje::sacar_admin_guardado) ||
         (tipo >= static_cast<std::uint16_t>(TipoMensaje::pedir_pase) &&
          tipo <= static_cast<std::uint16_t>(TipoMensaje::pedir_config_de_archivos)) ||
         tipo == static_cast<std::uint16_t>(TipoMensaje::pedir_config_de_red) ||
         tipo == static_cast<std::uint16_t>(TipoMensaje::esperar_prueba_de_puerto) ||
         (tipo >= static_cast<std::uint16_t>(TipoMensaje::crear_invitacion) &&
          tipo <= static_cast<std::uint16_t>(TipoMensaje::cambiar_config_de_red)) ||
         tipo == static_cast<std::uint16_t>(TipoMensaje::pedir_config_de_lista) ||
         tipo == static_cast<std::uint16_t>(TipoMensaje::cambiar_config_de_lista);
}

void escribir_sin_firma(Escritor& escritor, const Presentarse& mensaje) {
  escribir_nombre(escritor, mensaje.nombre);
  if (mensaje.codigo_dueno) {
    escritor.escribir_u8(static_cast<std::uint8_t>(mensaje.codigo_dueno->size()));
    escritor.escribir_bytes(*mensaje.codigo_dueno);
  } else {
    escritor.escribir_u8(0);
  }
  escritor.escribir_bytes(mensaje.clave);
  escritor.escribir_bytes(mensaje.equipo);
  escritor.escribir_texto(mensaje.contrasena, kMaximoBytesContrasena);
  if (mensaje.segundo_paso && *mensaje.segundo_paso >= kTopeCodigoSegundoPaso) {
    escritor.marcar_error();
  }
  escritor.escribir_u32(mensaje.segundo_paso.value_or(kSinCodigo));
  escritor.escribir_u32(mensaje.generacion);
}

std::vector<std::uint8_t> con_etiqueta(std::string_view etiqueta, const Presentarse& mensaje, std::uint16_t protocolo,
                                       gsl::span<const std::uint8_t> huella, gsl::span<const std::uint8_t> valor,
                                       const cifrado::LlavePublica* llave = nullptr) {
  std::vector<std::uint8_t> espacio;
  espacio.reserve(etiqueta.size() + sizeof(protocolo) + huella.size() + valor.size() + kMaximoCuerpoPresentacion);
  Escritor escritor(std::move(espacio));
  escritor.escribir_bytes(
      gsl::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(etiqueta.data()), etiqueta.size()));
  escritor.escribir_u16(protocolo);
  escritor.escribir_bytes(huella);
  escritor.escribir_bytes(valor);
  escribir_sin_firma(escritor, mensaje);
  if (llave != nullptr) {
    cifrado::escribir_llave(escritor, *llave);
  }
  return escritor.ok() ? std::move(escritor).soltar() : std::vector<std::uint8_t>();
}

std::vector<std::uint8_t> lo_que_se_firma(const Presentarse& mensaje, std::uint16_t protocolo,
                                          gsl::span<const std::uint8_t> huella,
                                          gsl::span<const std::uint8_t> valor_de_conexion) {
  return con_etiqueta("ventrik presentarse v5", mensaje, protocolo, huella, valor_de_conexion);
}

std::optional<std::array<std::uint8_t, kBytesDesafioDeLlave>> desafio_de_llave(
    const Presentarse& mensaje, std::uint16_t protocolo, gsl::span<const std::uint8_t> huella,
    gsl::span<const std::uint8_t> valor_de_llave) {
  auto firmado = mensaje.llave ? con_etiqueta("ventrik entrar con llave v2", mensaje, protocolo, huella, valor_de_llave,
                                              &mensaje.llave->llave)
                               : std::vector<std::uint8_t>();
  const auto desafio = !firmado.empty() ? cifrado::resumir(firmado) : std::nullopt;
  mbedtls_platform_zeroize(firmado.data(), firmado.size());
  return desafio;
}

void escribir(Escritor& escritor, const Presentarse& mensaje) {
  escribir_sin_firma(escritor, mensaje);
  if (!mensaje.llave) {
    escribir_firma(escritor, mensaje.firma);
    return;
  }
  if (!mensaje.firma.empty()) {
    escritor.marcar_error();
  }
  escritor.escribir_u8(0);
  cifrado::escribir_llave(escritor, mensaje.llave->llave);
  escribir_firma(escritor, mensaje.llave->permiso);
  escritor.escribir_bytes(mensaje.llave->datos);
  escribir_firma_de_llave(escritor, mensaje.llave->llave.algoritmo, mensaje.llave->firma);
}

void leer(Lector& lector, Presentarse& mensaje) {
  leer_nombre(lector, mensaje.nombre);
  const std::size_t largo = lector.leer_u8();
  if (largo != 0) {
    std::array<std::uint8_t, 16> codigo{};
    const auto bytes = lector.leer_bytes(codigo.size());
    if (largo != codigo.size() || !lector.ok()) {
      lector.marcar_error();
      return;
    }
    std::copy(bytes.begin(), bytes.end(), codigo.begin());
    mensaje.codigo_dueno = codigo;
  }
  const auto clave = lector.leer_bytes(mensaje.clave.size());
  const auto equipo = lector.leer_bytes(mensaje.equipo.size());
  mensaje.contrasena = lector.leer_texto(kMaximoBytesContrasena);
  const std::uint32_t codigo = lector.leer_u32();
  if (codigo != kSinCodigo) {
    mensaje.segundo_paso = codigo;
  }
  mensaje.generacion = lector.leer_u32();
  const std::size_t largo_firma = lector.leer_u8();
  if (largo_firma != 0) {
    leer_firma(lector, mensaje.firma, largo_firma);
  } else {
    auto publica = cifrado::leer_llave(lector);
    EntradaConLlave llave{publica ? std::move(*publica) : cifrado::LlavePublica{}, {}, {}, {}};
    leer_firma(lector, llave.permiso, lector.leer_u8());
    leer_fijos(lector, llave.datos);
    leer_firma_de_llave(lector, llave.llave.algoritmo, llave.firma);
    mensaje.llave = std::move(llave);
  }
  if (!lector.ok() || (codigo != kSinCodigo && codigo >= kTopeCodigoSegundoPaso)) {
    lector.marcar_error();
    return;
  }
  std::copy(clave.begin(), clave.end(), mensaje.clave.begin());
  std::copy(equipo.begin(), equipo.end(), mensaje.equipo.begin());
}

void escribir(Escritor& escritor, const Presentado& mensaje) {
  escritor.escribir_u32(mensaje.tu_id);
  escribir_rol(escritor, mensaje.rol);
  escribir_nombre(escritor, mensaje.servidor);
  escribir_lista(escritor, mensaje.canales, kMaximoCanalesEnLista,
                 [&escritor](const CanalInfo& canal) { escribir_canal(escritor, canal); });
  escribir_lista(escritor, mensaje.usuarios, kMaximoUsuariosEnLista,
                 [&escritor](const UsuarioInfo& usuario) { escribir_usuario(escritor, usuario); });
}

void leer(Lector& lector, Presentado& mensaje) {
  mensaje.tu_id = lector.leer_u32();
  mensaje.rol = leer_rol(lector);
  leer_nombre(lector, mensaje.servidor);
  leer_lista(lector, mensaje.canales, kMaximoCanalesEnLista,
             [&lector](CanalInfo& canal) { leer_canal(lector, canal); });
  leer_lista(lector, mensaje.usuarios, kMaximoUsuariosEnLista,
             [&lector](UsuarioInfo& usuario) { leer_usuario(lector, usuario); });
}

void escribir(Escritor& escritor, const PresentacionRechazada& mensaje) {
  escritor.escribir_u8(static_cast<std::uint8_t>(mensaje.motivo));
  escritor.escribir_u16(mensaje.espera);
}

void leer(Lector& lector, PresentacionRechazada& mensaje) {
  const std::uint8_t motivo = lector.leer_u8();
  if (motivo < static_cast<std::uint8_t>(MotivoPresentacion::nombre_invalido) ||
      motivo > static_cast<std::uint8_t>(kUltimoMotivoPresentacion)) {
    lector.marcar_error();
    return;
  }
  mensaje.motivo = static_cast<MotivoPresentacion>(motivo);
  mensaje.espera = lector.leer_u16();
}

void escribir(Escritor& escritor, const UsuarioEntro& mensaje) {
  escribir_usuario(escritor, mensaje.usuario);
}

void leer(Lector& lector, UsuarioEntro& mensaje) {
  leer_usuario(lector, mensaje.usuario);
}

void escribir(Escritor& escritor, const UsuarioSalio& mensaje) {
  escritor.escribir_u32(mensaje.id);
}

void leer(Lector& lector, UsuarioSalio& mensaje) {
  mensaje.id = lector.leer_u32();
}

void escribir(Escritor& escritor, const UsuarioCambioCanal& mensaje) {
  escritor.escribir_u32(mensaje.id);
  escritor.escribir_u32(mensaje.canal);
}

void leer(Lector& lector, UsuarioCambioCanal& mensaje) {
  mensaje.id = lector.leer_u32();
  mensaje.canal = lector.leer_u32();
}

void escribir(Escritor& escritor, const CanalCreado& mensaje) {
  escribir_canal(escritor, mensaje.canal);
}

void leer(Lector& lector, CanalCreado& mensaje) {
  leer_canal(lector, mensaje.canal);
}

void escribir(Escritor& escritor, const CanalCambiado& mensaje) {
  escribir_canal(escritor, mensaje.canal);
}

void leer(Lector& lector, CanalCambiado& mensaje) {
  leer_canal(lector, mensaje.canal);
}

void escribir(Escritor& escritor, const CanalBorrado& mensaje) {
  escritor.escribir_u32(mensaje.id);
  escritor.escribir_u32(mensaje.movidos_a);
}

void leer(Lector& lector, CanalBorrado& mensaje) {
  mensaje.id = lector.leer_u32();
  mensaje.movidos_a = lector.leer_u32();
}

void escribir(Escritor& escritor, const EntrarACanal& mensaje) {
  escritor.escribir_u32(mensaje.canal);
}

void leer(Lector& lector, EntrarACanal& mensaje) {
  mensaje.canal = lector.leer_u32();
}

void escribir(Escritor& escritor, const EnviarChat& mensaje) {
  escritor.escribir_u32(mensaje.canal);
  escribir_chat(escritor, mensaje.texto);
}

void leer(Lector& lector, EnviarChat& mensaje) {
  mensaje.canal = lector.leer_u32();
  leer_chat(lector, mensaje.texto);
}

void escribir(Escritor& escritor, const MensajeChat& mensaje) {
  escritor.escribir_u64(mensaje.id);
  escritor.escribir_u32(mensaje.canal);
  escritor.escribir_u32(mensaje.numero);
  escritor.escribir_u32(mensaje.autor_id);
  escribir_nombre(escritor, mensaje.autor);
  escritor.escribir_u64(mensaje.hora_ms);
  escribir_chat_o_adjunto(escritor, mensaje.texto, mensaje.adjunto);
}

void leer(Lector& lector, MensajeChat& mensaje) {
  mensaje.id = lector.leer_u64();
  mensaje.canal = lector.leer_u32();
  mensaje.numero = lector.leer_u32();
  mensaje.autor_id = lector.leer_u32();
  leer_nombre(lector, mensaje.autor);
  mensaje.hora_ms = lector.leer_u64();
  leer_chat_o_adjunto(lector, mensaje.texto, mensaje.adjunto);
}

void escribir(Escritor& escritor, const PedirHistorial& mensaje) {
  escritor.escribir_u32(mensaje.canal);
  escritor.escribir_u64(mensaje.desde);
  escribir_sentido(escritor, mensaje.sentido);
  if (mensaje.cantidad == 0 || mensaje.cantidad > kMaximoMensajesEnHistorial) {
    escritor.marcar_error();
  }
  escritor.escribir_u16(mensaje.cantidad);
}

void leer(Lector& lector, PedirHistorial& mensaje) {
  mensaje.canal = lector.leer_u32();
  mensaje.desde = lector.leer_u64();
  leer_sentido(lector, mensaje.sentido);
  mensaje.cantidad = lector.leer_u16();
  if (mensaje.cantidad == 0 || mensaje.cantidad > kMaximoMensajesEnHistorial) {
    lector.marcar_error();
  }
}

void escribir(Escritor& escritor, const Historial& mensaje) {
  escritor.escribir_u32(mensaje.canal);
  escritor.escribir_u64(mensaje.desde);
  escribir_sentido(escritor, mensaje.sentido);
  escritor.escribir_booleano(mensaje.hay_mas);
  std::uint64_t anterior = antes_del_primero(mensaje.sentido, mensaje.desde);
  escribir_lista(escritor, mensaje.mensajes, kMaximoMensajesEnHistorial,
                 [&escritor, &mensaje, &anterior](const MensajeGuardado& guardado) {
                   if (!sigue(mensaje.sentido, anterior, guardado.id)) {
                     escritor.marcar_error();
                   }
                   anterior = guardado.id;
                   escritor.escribir_u64(guardado.id);
                   escritor.escribir_u32(guardado.numero);
                   escribir_nombre(escritor, guardado.autor);
                   escritor.escribir_u64(guardado.hora_ms);
                   escribir_chat_o_adjunto(escritor, guardado.texto, guardado.adjunto);
                 });
}

void leer(Lector& lector, Historial& mensaje) {
  mensaje.canal = lector.leer_u32();
  mensaje.desde = lector.leer_u64();
  leer_sentido(lector, mensaje.sentido);
  mensaje.hay_mas = lector.leer_booleano();
  std::uint64_t anterior = antes_del_primero(mensaje.sentido, mensaje.desde);
  leer_lista(lector, mensaje.mensajes, kMaximoMensajesEnHistorial,
             [&lector, &mensaje, &anterior](MensajeGuardado& guardado) {
               guardado.id = lector.leer_u64();
               if (lector.ok() && !sigue(mensaje.sentido, anterior, guardado.id)) {
                 lector.marcar_error();
               }
               anterior = guardado.id;
               guardado.numero = lector.leer_u32();
               leer_nombre(lector, guardado.autor);
               guardado.hora_ms = lector.leer_u64();
               leer_chat_o_adjunto(lector, guardado.texto, guardado.adjunto);
             });
}

void escribir(Escritor& escritor, const CrearCanal& mensaje) {
  escribir_nombre(escritor, mensaje.nombre);
  escribir_tipo(escritor, mensaje.tipo, mensaje.solo_admins);
}

void leer(Lector& lector, CrearCanal& mensaje) {
  leer_nombre(lector, mensaje.nombre);
  leer_tipo(lector, mensaje.tipo, mensaje.solo_admins);
}

void escribir(Escritor& escritor, const CambiarCanal& mensaje) {
  escritor.escribir_u32(mensaje.canal);
  escribir_nombre(escritor, mensaje.nombre);
  escritor.escribir_booleano(mensaje.solo_admins);
}

void leer(Lector& lector, CambiarCanal& mensaje) {
  mensaje.canal = lector.leer_u32();
  leer_nombre(lector, mensaje.nombre);
  mensaje.solo_admins = lector.leer_booleano();
}

void escribir(Escritor& escritor, const MirarCanal& mensaje) {
  escritor.escribir_u32(mensaje.canal);
}

void leer(Lector& lector, MirarCanal& mensaje) {
  mensaje.canal = lector.leer_u32();
}

void escribir(Escritor& escritor, const Silenciar& mensaje) {
  escritor.escribir_u8(mensaje.silencio);
}

void leer(Lector& lector, Silenciar& mensaje) {
  mensaje.silencio = leer_silencio(lector);
}

void escribir(Escritor& escritor, const SilenciarPersonas& mensaje) {
  if (!son_ids_validos(mensaje.usuarios)) {
    escritor.marcar_error();
    return;
  }
  escribir_lista(escritor, mensaje.usuarios, kMaximoSilenciados,
                 [&escritor](std::uint32_t usuario) { escritor.escribir_u32(usuario); });
}

void leer(Lector& lector, SilenciarPersonas& mensaje) {
  leer_lista(lector, mensaje.usuarios, kMaximoSilenciados,
             [&lector](std::uint32_t& usuario) { usuario = lector.leer_u32(); });
  if (!son_ids_validos(mensaje.usuarios)) {
    lector.marcar_error();
  }
}

void escribir(Escritor& escritor, const DestinosDeSusurro& mensaje) {
  if (!es_lugar_de_susurro(mensaje.lugar) || !son_ids_validos(mensaje.personas)) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u8(mensaje.lugar);
  escritor.escribir_u32(mensaje.canal);
  escribir_lista(escritor, mensaje.personas, kMaximoPersonasEnSusurro,
                 [&escritor](std::uint32_t persona) { escritor.escribir_u32(persona); });
}

void leer(Lector& lector, DestinosDeSusurro& mensaje) {
  mensaje.lugar = lector.leer_u8();
  mensaje.canal = lector.leer_u32();
  leer_lista(lector, mensaje.personas, kMaximoPersonasEnSusurro,
             [&lector](std::uint32_t& persona) { persona = lector.leer_u32(); });
  if (!es_lugar_de_susurro(mensaje.lugar) || !son_ids_validos(mensaje.personas)) {
    lector.marcar_error();
  }
}

void escribir(Escritor& escritor, const UsuarioSilencio& mensaje) {
  escritor.escribir_u32(mensaje.id);
  escritor.escribir_u8(mensaje.silencio);
}

void leer(Lector& lector, UsuarioSilencio& mensaje) {
  mensaje.id = lector.leer_u32();
  mensaje.silencio = leer_silencio(lector);
}

void escribir(Escritor& escritor, const MensajesNuevos& mensaje) {
  escribir_lista(escritor, mensaje.canales, kMaximoCanalesEnLista, [&escritor](const Contador& contador) {
    escritor.escribir_u32(contador.canal);
    escritor.escribir_u32(contador.contador);
  });
}

void leer(Lector& lector, MensajesNuevos& mensaje) {
  leer_lista(lector, mensaje.canales, kMaximoCanalesEnLista, [&lector](Contador& contador) {
    contador.canal = lector.leer_u32();
    contador.contador = lector.leer_u32();
  });
}

void escribir(Escritor& escritor, const BorrarCanal& mensaje) {
  escritor.escribir_u32(mensaje.canal);
}

void leer(Lector& lector, BorrarCanal& mensaje) {
  mensaje.canal = lector.leer_u32();
}

void escribir(Escritor& escritor, const Negado& mensaje) {
  escritor.escribir_u16(static_cast<std::uint16_t>(mensaje.pedido));
  escritor.escribir_u8(static_cast<std::uint8_t>(mensaje.motivo));
}

void leer(Lector& lector, Negado& mensaje) {
  const std::uint16_t pedido = lector.leer_u16();
  const std::uint8_t motivo = lector.leer_u8();
  if (!lector.ok()) {
    return;
  }
  if (!es_pedido(pedido) || motivo < static_cast<std::uint8_t>(MotivoNegado::sin_permiso) ||
      motivo > static_cast<std::uint8_t>(kUltimoMotivoNegado)) {
    lector.marcar_error();
    return;
  }
  mensaje.pedido = static_cast<TipoMensaje>(pedido);
  mensaje.motivo = static_cast<MotivoNegado>(motivo);
}

void escribir(Escritor&, const Desplazado&) {}

void leer(Lector&, Desplazado&) {}

void escribir(Escritor& escritor, const NombrarAdmin& mensaje) {
  escritor.escribir_u32(mensaje.usuario);
  escritor.escribir_booleano(mensaje.admin);
}

void leer(Lector& lector, NombrarAdmin& mensaje) {
  mensaje.usuario = lector.leer_u32();
  mensaje.admin = lector.leer_booleano();
}

void escribir(Escritor& escritor, const UsuarioRol& mensaje) {
  escritor.escribir_u32(mensaje.id);
  escribir_rol(escritor, mensaje.rol);
}

void leer(Lector& lector, UsuarioRol& mensaje) {
  mensaje.id = lector.leer_u32();
  mensaje.rol = leer_rol(lector);
}

void escribir(Escritor& escritor, const LiberarNombre& mensaje) {
  escribir_nombre(escritor, mensaje.nombre);
}

void leer(Lector& lector, LiberarNombre& mensaje) {
  leer_nombre(lector, mensaje.nombre);
}

void escribir(Escritor& escritor, const AvisoDeSeguridad& mensaje) {
  if (mensaje.tipo < Seguridad::entrada_nueva || mensaje.tipo > kUltimaSeguridad) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u8(static_cast<std::uint8_t>(mensaje.tipo));
  escritor.escribir_u64(mensaje.hora_ms);
  escribir_nombre_o_nada(escritor, mensaje.quien);
  escribir_nombre_o_nada(escritor, mensaje.detalle);
}

void leer(Lector& lector, AvisoDeSeguridad& mensaje) {
  const std::uint8_t tipo = lector.leer_u8();
  mensaje.hora_ms = lector.leer_u64();
  leer_nombre_o_nada(lector, mensaje.quien);
  leer_nombre_o_nada(lector, mensaje.detalle);
  if (tipo < static_cast<std::uint8_t>(Seguridad::entrada_nueva) || tipo > static_cast<std::uint8_t>(kUltimaSeguridad)) {
    lector.marcar_error();
  }
  mensaje.tipo = static_cast<Seguridad>(tipo);
}

void escribir(Escritor& escritor, const CadenaDeClaves& mensaje) {
  cifrado::escribir_cadena(escritor, mensaje.cadena, true);
}

void leer(Lector& lector, CadenaDeClaves& mensaje) { cifrado::leer_cadena(lector, mensaje.cadena, true); }

void escribir(Escritor& escritor, const CambiarNombreServidor& mensaje) { escribir_nombre(escritor, mensaje.nombre); }

void leer(Lector& lector, CambiarNombreServidor& mensaje) { leer_nombre(lector, mensaje.nombre); }

void escribir(Escritor& escritor, const CambiarContrasenaServidor& mensaje) {
  escritor.escribir_texto(mensaje.contrasena, kMaximoBytesContrasena);
}

void leer(Lector& lector, CambiarContrasenaServidor& mensaje) {
  mensaje.contrasena = lector.leer_texto(kMaximoBytesContrasena);
}

void escribir(Escritor&, const PedirRegistro&) {}

void leer(Lector&, PedirRegistro&) {}

void escribir(Escritor& escritor, const SacarAdminGuardado& mensaje) { escribir_nombre(escritor, mensaje.nombre); }

void leer(Lector& lector, SacarAdminGuardado& mensaje) { leer_nombre(lector, mensaje.nombre); }

void escribir(Escritor& escritor, const NombreServidor& mensaje) { escribir_nombre(escritor, mensaje.nombre); }

void leer(Lector& lector, NombreServidor& mensaje) { leer_nombre(lector, mensaje.nombre); }

void escribir(Escritor& escritor, const RegistroDeSeguridad& mensaje) {
  escritor.escribir_booleano(mensaje.con_contrasena);
  escribir_lista(escritor, mensaje.admins, kMaximoAdminsEnRegistro, [&escritor](const AdminGuardado& admin) {
    escribir_nombre(escritor, admin.nombre);
    escritor.escribir_bytes(admin.clave);
  });
  escribir_lista(escritor, mensaje.entradas, kMaximoFilasDelRegistro,
                 [&escritor](const AvisoDeSeguridad& entrada) { escribir(escritor, entrada); });
}

void leer(Lector& lector, RegistroDeSeguridad& mensaje) {
  mensaje.con_contrasena = lector.leer_booleano();
  leer_lista(lector, mensaje.admins, kMaximoAdminsEnRegistro, [&lector](AdminGuardado& admin) {
    leer_nombre(lector, admin.nombre);
    const auto clave = lector.leer_bytes(admin.clave.size());
    if (lector.ok()) {
      std::copy(clave.begin(), clave.end(), admin.clave.begin());
    }
  });
  leer_lista(lector, mensaje.entradas, kMaximoFilasDelRegistro,
             [&lector](AvisoDeSeguridad& entrada) { leer(lector, entrada); });
}

void escribir(Escritor& escritor, const SegundoPaso& mensaje) {
  if (mensaje.codigo >= kTopeCodigoSegundoPaso) {
    escritor.marcar_error();
  }
  escritor.escribir_u32(mensaje.codigo);
}

void leer(Lector& lector, SegundoPaso& mensaje) {
  mensaje.codigo = lector.leer_u32();
  if (mensaje.codigo >= kTopeCodigoSegundoPaso) {
    lector.marcar_error();
  }
}

void escribir(Escritor& escritor, const PermitirSegundoPaso& mensaje) { escritor.escribir_u32(mensaje.usuario); }

void leer(Lector& lector, PermitirSegundoPaso& mensaje) { mensaje.usuario = lector.leer_u32(); }

void escribir(Escritor& escritor, const EstadoSegundoPaso& mensaje) {
  if (mensaje.falta > FaltaSegundoPaso::volver_a_entrar) {
    escritor.marcar_error();
  }
  escritor.escribir_u8(static_cast<std::uint8_t>(mensaje.falta));
  escritor.escribir_booleano(mensaje.todos);
}

void leer(Lector& lector, EstadoSegundoPaso& mensaje) {
  const std::uint8_t falta = lector.leer_u8();
  mensaje.todos = lector.leer_booleano();
  if (falta > static_cast<std::uint8_t>(FaltaSegundoPaso::volver_a_entrar)) {
    lector.marcar_error();
  }
  mensaje.falta = static_cast<FaltaSegundoPaso>(falta);
}

void escribir(Escritor& escritor, const QuitarSegundoPaso& mensaje) {
  escribir_nombre(escritor, mensaje.nombre);
}

void leer(Lector& lector, QuitarSegundoPaso& mensaje) {
  leer_nombre(lector, mensaje.nombre);
}

void escribir(Escritor& escritor, const ConfigurarSegundoPaso& mensaje) {
  escritor.escribir_bytes(mensaje.secreto);
}

void leer(Lector& lector, ConfigurarSegundoPaso& mensaje) {
  const auto secreto = lector.leer_bytes(mensaje.secreto.size());
  std::copy(secreto.begin(), secreto.end(), mensaje.secreto.begin());
}

void escribir(Escritor& escritor, const Ping& mensaje) {
  escritor.escribir_u64(mensaje.marca);
}

void leer(Lector& lector, Ping& mensaje) {
  mensaje.marca = lector.leer_u64();
}

void escribir(Escritor& escritor, const Pong& mensaje) {
  escritor.escribir_u64(mensaje.marca);
}

void leer(Lector& lector, Pong& mensaje) {
  mensaje.marca = lector.leer_u64();
}

void escribir(Escritor& escritor, const ClaveVoz& mensaje) {
  escritor.escribir_bytes(mensaje.identidad);
  escritor.escribir_booleano(mensaje.voz_fija);
  escritor.escribir_u64(mensaje.numero);
}

void leer(Lector& lector, ClaveVoz& mensaje) {
  const auto identidad = lector.leer_bytes(mensaje.identidad.size());
  std::copy(identidad.begin(), identidad.end(), mensaje.identidad.begin());
  mensaje.voz_fija = lector.leer_booleano();
  mensaje.numero = lector.leer_u64();
}

void escribir(Escritor&, const PedirConfigSeguridad&) {}

void leer(Lector&, PedirConfigSeguridad&) {}

void escribir(Escritor& escritor, const CambiarConfigSeguridad& mensaje) { escribir_seguridad(escritor, mensaje.seguridad); }

void leer(Lector& lector, CambiarConfigSeguridad& mensaje) { leer_seguridad(lector, mensaje.seguridad); }

void escribir(Escritor& escritor, const ConfigSeguridad& mensaje) {
  escribir_seguridad(escritor, mensaje.seguridad);
  escritor.escribir_booleano(mensaje.xp);
}

void leer(Lector& lector, ConfigSeguridad& mensaje) {
  leer_seguridad(lector, mensaje.seguridad);
  mensaje.xp = lector.leer_booleano();
}

void escribir(Escritor& escritor, const MedioSubida& mensaje) { escribir_medio(escritor, mensaje.medio); }

void leer(Lector& lector, MedioSubida& mensaje) { leer_medio(lector, mensaje.medio); }

void escribir(Escritor& escritor, const MedioBajada& mensaje) {
  escritor.escribir_u32(mensaje.origen);
  escribir_medio(escritor, mensaje.medio);
}

void leer(Lector& lector, MedioBajada& mensaje) {
  mensaje.origen = lector.leer_u32();
  leer_medio(lector, mensaje.medio);
}

bool operator==(const Adjunto& a, const Adjunto& b) {
  return a.id == b.id && a.nombre == b.nombre && a.tamano == b.tamano && a.huella == b.huella && a.tipo == b.tipo &&
         a.marca == b.marca;
}

bool operator==(const ConfigDeArchivos& a, const ConfigDeArchivos& b) {
  return a.tamano == b.tamano && a.retencion == b.retencion && a.si_no_se_puede == b.si_no_se_puede &&
         a.velocidad == b.velocidad;
}

std::size_t bytes_de(const Adjunto& adjunto) { return 60 + adjunto.nombre.size(); }

void escribir_adjunto(Escritor& escritor, const std::optional<Adjunto>& adjunto) {
  escritor.escribir_booleano(adjunto.has_value());
  if (!adjunto) {
    return;
  }
  if (!es_adjunto_valido(*adjunto)) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_bytes(adjunto->id);
  escritor.escribir_texto(adjunto->nombre, kMaximoBytesNombreArchivo);
  escritor.escribir_u64(adjunto->tamano);
  escritor.escribir_bytes(adjunto->huella);
  escritor.escribir_u8(static_cast<std::uint8_t>(adjunto->tipo));
  escritor.escribir_u8(adjunto->marca);
}

void leer_adjunto(Lector& lector, std::optional<Adjunto>& adjunto) {
  adjunto.reset();
  if (!lector.leer_booleano() || !lector.ok()) {
    return;
  }
  Adjunto leido;
  leer_fijos(lector, leido.id);
  leido.nombre = lector.leer_texto(kMaximoBytesNombreArchivo);
  leido.tamano = lector.leer_u64();
  leer_fijos(lector, leido.huella);
  leido.tipo = static_cast<TipoArchivo>(lector.leer_u8());
  leido.marca = lector.leer_u8();
  if (!lector.ok()) {
    return;
  }
  if (!es_adjunto_valido(leido)) {
    lector.marcar_error();
    return;
  }
  adjunto = std::move(leido);
}

bool es_valida(const ConfigDeArchivos& config) {
  return config.tamano < kTamanosMaximos.size() && config.retencion < kRetencionesElegibles &&
         static_cast<std::uint8_t>(config.si_no_se_puede) <= 1 && config.velocidad < kVelocidades.size();
}

void escribir_config_de_archivos(Escritor& escritor, const ConfigDeArchivos& config) {
  if (!es_valida(config)) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u8(config.tamano);
  escritor.escribir_u8(config.retencion);
  escritor.escribir_u8(static_cast<std::uint8_t>(config.si_no_se_puede));
  escritor.escribir_u8(config.velocidad);
}

void leer_config_de_archivos(Lector& lector, ConfigDeArchivos& config) {
  config.tamano = lector.leer_u8();
  config.retencion = lector.leer_u8();
  config.si_no_se_puede = static_cast<SiNoSePuedeAnalizar>(lector.leer_u8());
  config.velocidad = lector.leer_u8();
  if (lector.ok() && !es_valida(config)) {
    lector.marcar_error();
  }
}

void escribir(Escritor&, const PedirPase&) {}

void leer(Lector&, PedirPase&) {}

void escribir(Escritor& escritor, const Pase& mensaje) { escritor.escribir_bytes(mensaje.pase); }

void leer(Lector& lector, Pase& mensaje) { leer_fijos(lector, mensaje.pase); }

void escribir(Escritor& escritor, const PoliticaDeArchivos& mensaje) {
  if (!es_politica_valida(mensaje)) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u64(mensaje.tamano_maximo);
  escritor.escribir_booleano(mensaje.antivirus);
  escritor.escribir_u8(static_cast<std::uint8_t>(mensaje.si_no_se_puede));
  escritor.escribir_booleano(mensaje.rechaza_comprimidos);
  escritor.escribir_booleano(mensaje.comparte_base);
  escritor.escribir_u8(mensaje.retencion);
}

void leer(Lector& lector, PoliticaDeArchivos& mensaje) {
  mensaje.tamano_maximo = lector.leer_u64();
  mensaje.antivirus = lector.leer_booleano();
  mensaje.si_no_se_puede = static_cast<SiNoSePuedeAnalizar>(lector.leer_u8());
  mensaje.rechaza_comprimidos = lector.leer_booleano();
  mensaje.comparte_base = lector.leer_booleano();
  mensaje.retencion = lector.leer_u8();
  if (lector.ok() && !es_politica_valida(mensaje)) {
    lector.marcar_error();
  }
}

void escribir(Escritor&, const PedirConfigDeArchivos&) {}

void leer(Lector&, PedirConfigDeArchivos&) {}

void escribir(Escritor& escritor, const CambiarConfigDeArchivos& mensaje) {
  escribir_config_de_archivos(escritor, mensaje.config);
}

void leer(Lector& lector, CambiarConfigDeArchivos& mensaje) { leer_config_de_archivos(lector, mensaje.config); }

void escribir(Escritor& escritor, const ConfigDeArchivosDelServidor& mensaje) {
  if (!es_config_del_servidor_valida(mensaje)) {
    escritor.marcar_error();
    return;
  }
  escribir_config_de_archivos(escritor, mensaje.config);
  escritor.escribir_texto(mensaje.carpeta, kMaximoBytesCarpeta);
  escritor.escribir_u8(static_cast<std::uint8_t>(mensaje.antivirus));
  escritor.escribir_texto(mensaje.version_antivirus, kMaximoBytesVersionAntivirus);
  escritor.escribir_u64(mensaje.fecha_base_ms);
  escritor.escribir_booleano(mensaje.freshclam_avisa_vieja);
}

void leer(Lector& lector, ConfigDeArchivosDelServidor& mensaje) {
  leer_config_de_archivos(lector, mensaje.config);
  mensaje.carpeta = lector.leer_texto(kMaximoBytesCarpeta);
  mensaje.antivirus = static_cast<EstadoAntivirus>(lector.leer_u8());
  mensaje.version_antivirus = lector.leer_texto(kMaximoBytesVersionAntivirus);
  mensaje.fecha_base_ms = lector.leer_u64();
  mensaje.freshclam_avisa_vieja = lector.leer_booleano();
  if (lector.ok() && !es_config_del_servidor_valida(mensaje)) {
    lector.marcar_error();
  }
}

void escribir(Escritor& escritor, const EstadoDeArchivo& mensaje) {
  escritor.escribir_bytes(mensaje.archivo);
  escritor.escribir_u32(mensaje.canal);
  escritor.escribir_u8(mensaje.estado);
}

void leer(Lector& lector, EstadoDeArchivo& mensaje) {
  leer_fijos(lector, mensaje.archivo);
  mensaje.canal = lector.leer_u32();
  mensaje.estado = lector.leer_u8();
}

std::optional<Marco> separar_datagrama(gsl::span<const std::uint8_t> datos) {
  if (datos.size() > kMaximoDatagrama) {
    return std::nullopt;
  }
  Lector lector(datos);
  Marco marco;
  marco.tipo = lector.leer_u16();
  const auto cuerpo = lector.leer_bytes(lector.restante());
  if (!lector.terminado()) {
    return std::nullopt;
  }
  marco.cuerpo.assign(cuerpo.begin(), cuerpo.end());
  return marco;
}

}
