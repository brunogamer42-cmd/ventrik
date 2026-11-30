#include "directory/topes_directorio.h"
#include "relay/filtros.h"
#include <algorithm>
#include <chrono>
#include <cmath>

namespace ventrik::directorio {
namespace {
template <typename Mapa, typename Clave>
void bajar(Mapa& mapa, const Clave& clave) {
  if (const auto i = mapa.find(clave); i != mapa.end()) {
    if (i->second <= 1) mapa.erase(i); else --i->second;
  }
}
template <typename Mapa, typename Clave>
std::size_t contar(const Mapa& mapa, const Clave& clave) {
  const auto i = mapa.find(clave);
  return i == mapa.end() ? 0 : i->second;
}
std::uint32_t segundos_de_espera(double cantidad) {
  return static_cast<std::uint32_t>(std::max(1.0, std::ceil(cantidad)));
}
}
ClaveDeRelay clave_de_relay(const protocolo::RelayDeFicha& relay) {
  ClaveDeRelay clave;
  clave.huella = relay.huella;
  if (relay.camino.tipo == protocolo::TipoDeCamino::nombre) {
    clave.nombre = relay.camino.nombre;
    for (char& letra : clave.nombre) if (letra >= 'A' && letra <= 'Z') letra = static_cast<char>(letra + 32);
  } else {
    clave.ip = servidor::clave_de_tope(relay.camino.direccion);
  }
  return clave;
}
LugarDeFicha lugar_de(const red::Direccion& origen, const std::optional<protocolo::RelayDeFicha>& relay) {
  LugarDeFicha lugar;
  lugar.ip = servidor::clave_de_tope(origen);
  lugar.bloque = relay::bloque_de(origen, 48);
  if (relay.has_value()) lugar.relay = clave_de_relay(*relay);
  return lugar;
}
TopesDeFichas::TopesDeFichas(const OpcionesDirectorio& opciones, Instante ahora)
    : opciones_(opciones), nuevas_(opciones.nuevas_por_segundo, opciones.nuevas_por_segundo, ahora) {}

std::optional<Negativa> TopesDeFichas::admitir(const LugarDeFicha& lugar, const Llenado& llenado,
                                               std::size_t bytes, Instante ahora) {
  if (llenado.fichas >= opciones_.fichas || llenado.bytes + bytes > opciones_.bytes_de_fichas) {
    return Negativa{protocolo::MotivoDirectorio::lleno, 600};
  }

  const std::size_t fichas_ip = contar(por_ip_, lugar.ip);
  const std::size_t fichas_bloque = contar(por_bloque_, lugar.bloque);
  const std::size_t fichas_relay = lugar.relay ? contar(por_relay_, *lugar.relay) : 0;
  if (fichas_ip >= opciones_.fichas_por_ip || fichas_bloque >= opciones_.fichas_por_red ||
      (lugar.relay && fichas_relay >= opciones_.fichas_por_relay)) {
    return Negativa{protocolo::MotivoDirectorio::demasiados_desde_tu_red, 3600};
  }

  const auto castigo = castigadas_.find(lugar.ip);
  if (castigo != castigadas_.end()) {
    if (ahora < castigo->second)
      return Negativa{protocolo::MotivoDirectorio::demasiado_rapido,
                      segundos_de_espera(std::chrono::duration<double>(castigo->second - ahora).count())};
    castigadas_.erase(castigo);
  }

  if (llenado.pendientes >= opciones_.pendientes_en_total ||
      llenado.bytes_pendientes + bytes > opciones_.bytes_de_pendientes) {
    return Negativa{protocolo::MotivoDirectorio::demasiado_rapido, 60};
  }

  if (lugar.relay.has_value()) {
    const std::size_t pendientes = contar(pendientes_por_relay_, *lugar.relay);
    const std::size_t pendientes_ip = contar(pendientes_por_relay_e_ip_, std::make_pair(*lugar.relay, lugar.ip));
    if (pendientes >= opciones_.pendientes_por_relay || pendientes_ip >= opciones_.pendientes_por_relay_por_ip) {
      return Negativa{protocolo::MotivoDirectorio::demasiado_rapido, 60};
    }
  }

  const auto existente = nuevas_por_ip_.find(lugar.ip);
  servidor::Cubeta de_ip = existente == nuevas_por_ip_.end()
                               ? servidor::Cubeta(opciones_.nuevas_por_ip_por_minuto,
                                                  opciones_.nuevas_por_ip_por_minuto / 60.0, ahora)
                               : existente->second;
  servidor::Cubeta total = nuevas_;

  if (!de_ip.tomar(ahora))
    return Negativa{protocolo::MotivoDirectorio::demasiado_rapido,
                    segundos_de_espera(60.0 / opciones_.nuevas_por_ip_por_minuto)};
  if (!total.tomar(ahora))
    return Negativa{protocolo::MotivoDirectorio::demasiado_rapido,
                    segundos_de_espera(1.0 / opciones_.nuevas_por_segundo)};
  if (existente == nuevas_por_ip_.end() && nuevas_por_ip_.size() >= kMaximoIpsDeTopes) {
    for (auto i = nuevas_por_ip_.begin(); i != nuevas_por_ip_.end();) {
      if (i->second.llena(ahora)) i = nuevas_por_ip_.erase(i); else ++i;
    }
    if (nuevas_por_ip_.size() >= kMaximoIpsDeTopes)
      return Negativa{protocolo::MotivoDirectorio::demasiado_rapido,
                      segundos_de_espera(60.0 / opciones_.nuevas_por_ip_por_minuto)};
  }
  nuevas_por_ip_[lugar.ip] = de_ip;
  nuevas_ = total;
  return std::nullopt;
}
std::optional<Negativa> TopesDeFichas::mover(const LugarDeFicha& de, const LugarDeFicha& a, bool pendiente) {
  if ((a.ip != de.ip && contar(por_ip_, a.ip) >= opciones_.fichas_por_ip) ||
      (a.bloque != de.bloque && contar(por_bloque_, a.bloque) >= opciones_.fichas_por_red))
    return Negativa{protocolo::MotivoDirectorio::demasiados_desde_tu_red, 3600};
  if (pendiente && a.relay.has_value() && a.ip != de.ip &&
      contar(pendientes_por_relay_e_ip_, std::make_pair(*a.relay, a.ip)) >= opciones_.pendientes_por_relay_por_ip)
    return Negativa{protocolo::MotivoDirectorio::demasiado_rapido, 60};
  restar(de, pendiente);
  sumar(a, pendiente);
  return std::nullopt;
}
void TopesDeFichas::sumar(const LugarDeFicha& lugar, bool pendiente) {
  ++por_ip_[lugar.ip];
  ++por_bloque_[lugar.bloque];
  if (!lugar.relay.has_value()) return;
  ++por_relay_[*lugar.relay];
  if (pendiente) {
    ++pendientes_por_relay_[*lugar.relay];
    ++pendientes_por_relay_e_ip_[std::make_pair(*lugar.relay, lugar.ip)];
  }
}
void TopesDeFichas::confirmar(const LugarDeFicha& lugar) {
  if (!lugar.relay.has_value()) return;
  bajar(pendientes_por_relay_, *lugar.relay);
  bajar(pendientes_por_relay_e_ip_, std::make_pair(*lugar.relay, lugar.ip));
}
void TopesDeFichas::restar(const LugarDeFicha& lugar, bool pendiente) {
  bajar(por_ip_, lugar.ip);
  bajar(por_bloque_, lugar.bloque);
  if (!lugar.relay.has_value()) return;
  bajar(por_relay_, *lugar.relay);
  if (pendiente) {
    bajar(pendientes_por_relay_, *lugar.relay);
    bajar(pendientes_por_relay_e_ip_, std::make_pair(*lugar.relay, lugar.ip));
  }
}
void TopesDeFichas::castigar(const red::ClaveDeIp& ip, Instante ahora) {
  if (castigadas_.find(ip) == castigadas_.end() && castigadas_.size() >= kMaximoIpsDeTopes) {
    castigadas_.erase(std::min_element(castigadas_.begin(), castigadas_.end(),
                                       [](const auto& a, const auto& b) { return a.second < b.second; }));
  }
  castigadas_[ip] = ahora + opciones_.castigo_por_pendiente;
}
bool TopesDeFichas::tiene(const red::ClaveDeIp& ip) const {
  return por_ip_.find(ip) != por_ip_.end();
}

}
