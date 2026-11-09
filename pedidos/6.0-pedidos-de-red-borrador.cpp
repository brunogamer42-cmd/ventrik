#include "common/protocol/pedidos.h"

#include <algorithm>

#include "common/texto.h"

namespace ventrik::protocolo {
namespace {

template <std::size_t N>
void escribir_fijos(Escritor& escritor, const std::array<std::uint8_t, N>& datos) {
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(datos.data(), datos.size()));
}

template <std::size_t N>
void leer_fijos(Lector& lector, std::array<std::uint8_t, N>& destino) {
  const auto bytes = lector.leer_bytes(N);
  if (bytes.size() != N) {
    lector.marcar_error();
    return;
  }
  std::copy(bytes.begin(), bytes.end(), destino.begin());
}

bool es_letra_de_codigo(std::uint8_t letra) {
  return (letra >= static_cast<std::uint8_t>('A') && letra <= static_cast<std::uint8_t>('Z')) ||
         (letra >= static_cast<std::uint8_t>('2') && letra <= static_cast<std::uint8_t>('7'));
}

bool es_codigo_valido(const CodigoCorto& codigo) {
  return std::all_of(codigo.begin(), codigo.end(), [](std::uint8_t letra) { return es_letra_de_codigo(letra); });
}

void escribir_invitacion_info(Escritor& escritor, const InvitacionInfo& info) {
  if (!info.creador.empty() && !es_nombre_valido(info.creador)) {
    escritor.marcar_error();
    return;
  }
  if (!info.usada_por.empty() && !es_nombre_valido(info.usada_por)) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u32(info.id);
  escritor.escribir_texto(info.creador, kMaximoBytesNombre);
  escritor.escribir_texto(info.usada_por, kMaximoBytesNombre);
  escritor.escribir_u64(info.creada_ms);
  escritor.escribir_u64(info.vence_ms);
  escritor.escribir_u16(info.usos_maximos);
  escritor.escribir_u16(info.usos);
  escritor.escribir_booleano(info.sin_contrasena);
  escritor.escribir_booleano(info.temporal);
  escritor.escribir_booleano(info.un_solo_uso);
  escritor.escribir_booleano(info.anulada);
}

void leer_invitacion_info(Lector& lector, InvitacionInfo& info) {
  info.id = lector.leer_u32();
  if (!lector.ok()) {
    return;
  }
  info.creador = lector.leer_texto(kMaximoBytesNombre);
  if (!lector.ok()) {
    return;
  }
  if (!info.creador.empty() && !es_nombre_valido(info.creador)) {
    lector.marcar_error();
    return;
  }
  info.usada_por = lector.leer_texto(kMaximoBytesNombre);
  if (!lector.ok()) {
    return;
  }
  if (!info.usada_por.empty() && !es_nombre_valido(info.usada_por)) {
    lector.marcar_error();
    return;
  }
  info.creada_ms = lector.leer_u64();
  if (!lector.ok()) {
    return;
  }
  info.vence_ms = lector.leer_u64();
  if (!lector.ok()) {
    return;
  }
  info.usos_maximos = lector.leer_u16();
  if (!lector.ok()) {
    return;
  }
  info.usos = lector.leer_u16();
  if (!lector.ok()) {
    return;
  }
  info.sin_contrasena = lector.leer_booleano();
  if (!lector.ok()) {
    return;
  }
  info.temporal = lector.leer_booleano();
  if (!lector.ok()) {
    return;
  }
  info.un_solo_uso = lector.leer_booleano();
  if (!lector.ok()) {
    return;
  }
  info.anulada = lector.leer_booleano();
}

void escribir_estado_de_red(Escritor& escritor, const EstadoDeRed& estado) {
  if (static_cast<std::uint8_t>(estado.upnp) > static_cast<std::uint8_t>(kUltimoEstadoUpnp) ||
      static_cast<std::uint8_t>(estado.relay) > static_cast<std::uint8_t>(kUltimoEstadoRelay)) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u8(static_cast<std::uint8_t>(estado.upnp));
  escritor.escribir_u8(static_cast<std::uint8_t>(estado.relay));
  escritor.escribir_booleano(estado.ip_del_relay.has_value());
  if (estado.ip_del_relay) {
    escribir_direccion(escritor, *estado.ip_del_relay);
    if (!escritor.ok()) {
      return;
    }
  }
  escritor.escribir_booleano(estado.ip_del_modem.has_value());
  if (estado.ip_del_modem) {
    escribir_direccion(escritor, *estado.ip_del_modem);
  }
}

void leer_estado_de_red(Lector& lector, EstadoDeRed& estado) {
  const std::uint8_t upnp = lector.leer_u8();
  if (!lector.ok()) {
    return;
  }
  const std::uint8_t relay = lector.leer_u8();
  if (!lector.ok()) {
    return;
  }
  if (upnp > static_cast<std::uint8_t>(kUltimoEstadoUpnp) ||
      relay > static_cast<std::uint8_t>(kUltimoEstadoRelay)) {
    lector.marcar_error();
    return;
  }
  estado.upnp = static_cast<EstadoUpnp>(upnp);
  estado.relay = static_cast<EstadoRelay>(relay);
  const bool hay_relay = lector.leer_booleano();
  if (!lector.ok()) {
    return;
  }
  if (hay_relay) {
    red::Direccion direccion;
    leer_direccion(lector, direccion);
    if (!lector.ok()) {
      return;
    }
    estado.ip_del_relay = direccion;
  } else {
    estado.ip_del_relay.reset();
  }
  const bool hay_modem = lector.leer_booleano();
  if (!lector.ok()) {
    return;
  }
  if (hay_modem) {
    red::Direccion direccion;
    leer_direccion(lector, direccion);
    if (!lector.ok()) {
      return;
    }
    estado.ip_del_modem = direccion;
  } else {
    estado.ip_del_modem.reset();
  }
}

}

bool es_opciones_de_invitacion_validas(const OpcionesDeInvitacion& opciones) {
  return static_cast<std::size_t>(opciones.vence) < kVencimientosDeInvitacion.size() &&
         static_cast<std::size_t>(opciones.usos) < kUsosDeInvitacion.size();
}

void escribir_opciones_de_invitacion(Escritor& escritor, const OpcionesDeInvitacion& opciones) {
  if (!es_opciones_de_invitacion_validas(opciones)) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u8(opciones.vence);
  escritor.escribir_u8(opciones.usos);
  escritor.escribir_booleano(opciones.sin_contrasena);
  escritor.escribir_booleano(opciones.temporal);
  escritor.escribir_booleano(opciones.un_solo_uso);
}

void leer_opciones_de_invitacion(Lector& lector, OpcionesDeInvitacion& opciones) {
  opciones.vence = lector.leer_u8();
  if (!lector.ok()) {
    return;
  }
  opciones.usos = lector.leer_u8();
  if (!lector.ok()) {
    return;
  }
  opciones.sin_contrasena = lector.leer_booleano();
  if (!lector.ok()) {
    return;
  }
  opciones.temporal = lector.leer_booleano();
  if (!lector.ok()) {
    return;
  }
  opciones.un_solo_uso = lector.leer_booleano();
  if (!es_opciones_de_invitacion_validas(opciones)) {
    lector.marcar_error();
  }
}

void escribir_letras_de_codigo(Escritor& escritor, const CodigoCorto& codigo) {
  if (!es_codigo_valido(codigo)) {
    escritor.marcar_error();
    return;
  }
  escribir_fijos(escritor, codigo);
}

void leer_letras_de_codigo(Lector& lector, CodigoCorto& codigo) {
  leer_fijos(lector, codigo);
  if (!es_codigo_valido(codigo)) {
    lector.marcar_error();
  }
}

void escribir(Escritor& escritor, const UsarInvitacion& mensaje) {
  if (mensaje.clase == ClaseDeInvitacion::enlace) {
    escritor.escribir_u8(static_cast<std::uint8_t>(ClaseDeInvitacion::enlace));
    escribir_fijos(escritor, mensaje.secreto);
  } else if (mensaje.clase == ClaseDeInvitacion::codigo_corto) {
    escritor.escribir_u8(static_cast<std::uint8_t>(ClaseDeInvitacion::codigo_corto));
    if (!es_codigo_valido(mensaje.codigo)) {
      escritor.marcar_error();
      return;
    }
    escribir_letras_de_codigo(escritor, mensaje.codigo);
  } else {
    escritor.marcar_error();
    return;
  }
}

void leer(Lector& lector, UsarInvitacion& mensaje) {
  const std::uint8_t clase_byte = lector.leer_u8();
  if (!lector.ok()) {
    return;
  }
  mensaje.clase = static_cast<ClaseDeInvitacion>(clase_byte);
  if (mensaje.clase == ClaseDeInvitacion::enlace) {
    leer_fijos(lector, mensaje.secreto);
  } else if (mensaje.clase == ClaseDeInvitacion::codigo_corto) {
    leer_letras_de_codigo(lector, mensaje.codigo);
  } else {
    lector.marcar_error();
  }
}

void escribir(Escritor& escritor, const CrearInvitacion& mensaje) {
  escribir_opciones_de_invitacion(escritor, mensaje.opciones);
}

void leer(Lector& lector, CrearInvitacion& mensaje) {
  leer_opciones_de_invitacion(lector, mensaje.opciones);
}

void escribir(Escritor&, const PedirInvitaciones&) {}

void leer(Lector&, PedirInvitaciones&) {}

void escribir(Escritor& escritor, const AnularInvitacion& mensaje) {
  escritor.escribir_u32(mensaje.id);
}

void leer(Lector& lector, AnularInvitacion& mensaje) {
  mensaje.id = lector.leer_u32();
}

void escribir(Escritor& escritor, const InvitacionCreada& mensaje) {
  escritor.escribir_u32(mensaje.id);
  escribir_fijos(escritor, mensaje.secreto);
  if (!es_codigo_valido(mensaje.codigo)) {
    escritor.marcar_error();
    return;
  }
  escribir_letras_de_codigo(escritor, mensaje.codigo);
  escritor.escribir_u64(mensaje.vence_ms);
  escribir_caminos(escritor, mensaje.caminos);
}

void leer(Lector& lector, InvitacionCreada& mensaje) {
  mensaje.id = lector.leer_u32();
  if (!lector.ok()) {
    return;
  }
  leer_fijos(lector, mensaje.secreto);
  if (!lector.ok()) {
    return;
  }
  leer_letras_de_codigo(lector, mensaje.codigo);
  if (!lector.ok()) {
    return;
  }
  mensaje.vence_ms = lector.leer_u64();
  if (!lector.ok()) {
    return;
  }
  leer_caminos(lector, mensaje.caminos);
}

void escribir(Escritor& escritor, const ListaDeInvitaciones& mensaje) {
  if (mensaje.lista.size() > kMaximoInvitaciones) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u16(static_cast<std::uint16_t>(mensaje.lista.size()));
  for (const auto& info : mensaje.lista) {
    escribir_invitacion_info(escritor, info);
    if (!escritor.ok()) {
      return;
    }
  }
}

void leer(Lector& lector, ListaDeInvitaciones& mensaje) {
  const std::uint16_t cantidad = lector.leer_u16();
  if (!lector.ok()) {
    return;
  }
  if (static_cast<std::size_t>(cantidad) > kMaximoInvitaciones) {
    lector.marcar_error();
    return;
  }
  mensaje.lista.clear();
  for (std::uint16_t i = 0; i < cantidad; ++i) {
    InvitacionInfo info;
    leer_invitacion_info(lector, info);
    if (!lector.ok()) {
      return;
    }
    mensaje.lista.push_back(info);
  }
}

void escribir(Escritor&, const PedirConfigDeRed&) {}

void leer(Lector&, PedirConfigDeRed&) {}

void escribir(Escritor& escritor, const CambiarConfigDeRed& mensaje) {
  escribir_config_de_red(escritor, mensaje.config);
}

void leer(Lector& lector, CambiarConfigDeRed& mensaje) {
  leer_config_de_red(lector, mensaje.config);
}

void escribir(Escritor& escritor, const ConfigDeRedDelServidor& mensaje) {
  escribir_config_de_red(escritor, mensaje.config);
  if (!escritor.ok()) {
    return;
  }
  escribir_estado_de_red(escritor, mensaje.estado);
}

void leer(Lector& lector, ConfigDeRedDelServidor& mensaje) {
  leer_config_de_red(lector, mensaje.config);
  if (!lector.ok()) {
    return;
  }
  leer_estado_de_red(lector, mensaje.estado);
}

void escribir(Escritor& escritor, const EsperarPruebaDePuerto& mensaje) {
  escribir_fijos(escritor, mensaje.numero);
}

void leer(Lector& lector, EsperarPruebaDePuerto& mensaje) {
  leer_fijos(lector, mensaje.numero);
}
}
