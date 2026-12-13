#include "common/protocol/pedidos.h"

#include <algorithm>
#include <utility>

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
  return (letra >= 'A' && letra <= 'Z') || (letra >= '2' && letra <= '7');
}

bool es_codigo_valido(const CodigoCorto& codigo) {
  return std::all_of(codigo.begin(), codigo.end(), es_letra_de_codigo);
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
  info.creador = lector.leer_texto(kMaximoBytesNombre);
  if (!info.creador.empty() && !es_nombre_valido(info.creador)) {
    lector.marcar_error();
    return;
  }
  info.usada_por = lector.leer_texto(kMaximoBytesNombre);
  if (!info.usada_por.empty() && !es_nombre_valido(info.usada_por)) {
    lector.marcar_error();
    return;
  }
  info.creada_ms = lector.leer_u64();
  info.vence_ms = lector.leer_u64();
  info.usos_maximos = lector.leer_u16();
  info.usos = lector.leer_u16();
  info.sin_contrasena = lector.leer_booleano();
  info.temporal = lector.leer_booleano();
  info.un_solo_uso = lector.leer_booleano();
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
  }
  escritor.escribir_booleano(estado.ip_del_modem.has_value());
  if (estado.ip_del_modem) {
    escribir_direccion(escritor, *estado.ip_del_modem);
  }
}

void leer_estado_de_red(Lector& lector, EstadoDeRed& estado) {
  const std::uint8_t upnp = lector.leer_u8();
  const std::uint8_t relay = lector.leer_u8();
  if (upnp > static_cast<std::uint8_t>(kUltimoEstadoUpnp) ||
      relay > static_cast<std::uint8_t>(kUltimoEstadoRelay)) {
    lector.marcar_error();
    return;
  }
  estado.upnp = static_cast<EstadoUpnp>(upnp);
  estado.relay = static_cast<EstadoRelay>(relay);
  if (lector.leer_booleano()) {
    leer_direccion(lector, estado.ip_del_relay.emplace());
  }
  if (lector.leer_booleano()) {
    leer_direccion(lector, estado.ip_del_modem.emplace());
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
  opciones.usos = lector.leer_u8();
  opciones.sin_contrasena = lector.leer_booleano();
  opciones.temporal = lector.leer_booleano();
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
    escribir_letras_de_codigo(escritor, mensaje.codigo);
  } else {
    escritor.marcar_error();
    return;
  }
}

void leer(Lector& lector, UsarInvitacion& mensaje) {
  const std::uint8_t clase_byte = lector.leer_u8();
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
  escribir_letras_de_codigo(escritor, mensaje.codigo);
  escritor.escribir_u64(mensaje.vence_ms);
  escribir_caminos(escritor, mensaje.caminos);
}

void leer(Lector& lector, InvitacionCreada& mensaje) {
  mensaje.id = lector.leer_u32();
  leer_fijos(lector, mensaje.secreto);
  leer_letras_de_codigo(lector, mensaje.codigo);
  mensaje.vence_ms = lector.leer_u64();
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
  if (static_cast<std::size_t>(cantidad) > kMaximoInvitaciones) {
    lector.marcar_error();
    return;
  }
  mensaje.lista.clear();
  for (std::uint16_t i = 0; i < cantidad; ++i) {
    InvitacionInfo info;
    leer_invitacion_info(lector, info);
    mensaje.lista.push_back(std::move(info));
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
  const auto& origen = mensaje.origen;
  const bool v4 = origen && origen->familia == red::Familia::ipv4;
  const bool v6 = origen && origen->familia == red::Familia::ipv6;
  escritor.escribir_u8(static_cast<std::uint8_t>(v4 ? 4 : (v6 ? 6 : 0)));
  escritor.escribir_u32(v4 ? origen->ipv4 : 0);
  escribir_fijos(escritor, v6 ? origen->ipv6 : std::array<std::uint8_t, 16>{});
}

void leer(Lector& lector, EsperarPruebaDePuerto& mensaje) {
  leer_fijos(lector, mensaje.numero);
  const std::uint8_t familia = lector.leer_u8();
  const std::uint32_t ipv4 = lector.leer_u32();
  std::array<std::uint8_t, 16> ipv6{};
  leer_fijos(lector, ipv6);
  mensaje.origen.reset();
  if (!lector.ok()) return;
  const bool sin_ipv6 = std::all_of(ipv6.begin(), ipv6.end(), [](std::uint8_t byte) { return byte == 0; });
  red::Direccion direccion;
  direccion.puerto = 0;
  if (familia == 0 && ipv4 == 0 && sin_ipv6) return;
  if (familia == 4 && sin_ipv6) {
    direccion.ipv4 = ipv4;
  } else if (familia == 6 && ipv4 == 0) {
    direccion.familia = red::Familia::ipv6;
    direccion.ipv6 = ipv6;
  } else {
    lector.marcar_error();
    return;
  }
  mensaje.origen = direccion;
}
}
