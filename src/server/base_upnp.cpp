#include "server/base.h"

#include <sqlite3.h>

#include "server/consulta.h"

namespace ventrik::servidor {
namespace {
constexpr std::size_t kMaximoReenviosUpnp = 64;
constexpr std::size_t kMaximoBytesIpInterna = 64;
}

std::vector<ReenvioUpnp> Base::reenvios_upnp() {
  if (!es_su_hilo()) {
    return {};
  }
  std::vector<ReenvioUpnp> resultado;
  Consulta consulta(base_, "SELECT puerto_externo, udp, ip_interna, puerto_interno, vence FROM reenvios_upnp ORDER BY puerto_externo, udp LIMIT ?1");
  consulta.entero(1, static_cast<std::int64_t>(kMaximoReenviosUpnp));
  int paso = consulta.paso();
  while (paso == SQLITE_ROW) {
    const std::int64_t p_ext = consulta.columna_entero(0);
    const std::int64_t udp = consulta.columna_entero(1);
    const std::string ip = consulta.columna_texto(2);
    const std::int64_t p_int = consulta.columna_entero(3);
    const std::int64_t vence = consulta.columna_entero(4);
    if (p_ext >= 1 && p_ext <= 65535 && (udp == 0 || udp == 1) && !ip.empty() && ip.size() <= kMaximoBytesIpInterna && p_int >= 1 && p_int <= 65535 && vence >= 0) {
      resultado.push_back({static_cast<std::uint16_t>(p_ext), udp == 1, ip, static_cast<std::uint16_t>(p_int), static_cast<std::uint64_t>(vence)});
    }
    paso = consulta.paso();
  }
  if (paso != SQLITE_DONE) {
    return {};
  }
  return resultado;
}

bool Base::anotar_reenvio_upnp(const ReenvioUpnp& reenvio) {
  if (!es_su_hilo() || reenvio.puerto_externo == 0 || reenvio.puerto_interno == 0 || reenvio.ip_interna.empty() || reenvio.ip_interna.size() > kMaximoBytesIpInterna || reenvio.vence_ms > kMaximoMs) {
    return false;
  }
  Consulta cuenta(base_, "SELECT COUNT(*) FROM reenvios_upnp WHERE NOT (puerto_externo = ?1 AND udp = ?2)");
  cuenta.entero(1, reenvio.puerto_externo).entero(2, reenvio.udp ? 1 : 0);
  if (cuenta.paso() != SQLITE_ROW) {
    return false;
  }
  if (cuenta.columna_entero(0) >= static_cast<std::int64_t>(kMaximoReenviosUpnp)) {
    return false;
  }
  Consulta insertar(base_, "INSERT OR REPLACE INTO reenvios_upnp(puerto_externo, udp, ip_interna, puerto_interno, vence) VALUES (?1, ?2, ?3, ?4, ?5)");
  insertar.entero(1, reenvio.puerto_externo).entero(2, reenvio.udp ? 1 : 0).texto(3, reenvio.ip_interna).entero(4, reenvio.puerto_interno).entero(5, static_cast<std::int64_t>(reenvio.vence_ms));
  return insertar.paso() == SQLITE_DONE;
}

bool Base::quitar_reenvio_upnp(std::uint16_t puerto_externo, bool udp) {
  if (!es_su_hilo()) {
    return false;
  }
  Consulta borrar(base_, "DELETE FROM reenvios_upnp WHERE puerto_externo = ?1 AND udp = ?2");
  borrar.entero(1, puerto_externo).entero(2, udp ? 1 : 0);
  return borrar.paso() == SQLITE_DONE;
}
}
