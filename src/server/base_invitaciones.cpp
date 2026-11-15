#include "server/base.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <sqlite3.h>

#include "server/consulta.h"

namespace ventrik::servidor {
namespace {
const char kColumnas[] =
    "id, creador, creada, vence, usos_maximos, usos, sin_contrasena, temporal, un_solo_uso, anulada, "
    "(SELECT usuario FROM usos_de_invitaciones WHERE invitacion = invitaciones.id ORDER BY rowid DESC LIMIT 1)";

const char kActiva[] =
    "anulada = 0 AND (vence = 0 OR vence > ?1) AND (usos_maximos = 0 OR usos < usos_maximos)";

const char kFin[] =
    "CASE WHEN anulada <> 0 THEN anulada WHEN usos_maximos <> 0 AND usos >= usos_maximos "
    "THEN IFNULL((SELECT MAX(cuando) FROM usos_de_invitaciones WHERE invitacion = invitaciones.id), creada) "
    "ELSE vence END";

const std::string kSelectInvitaciones =
    std::string("SELECT ") + kColumnas + " FROM invitaciones WHERE (" + kActiva + ") OR "
    "((anulada <> 0 OR (usos_maximos <> 0 AND usos >= usos_maximos)) AND (" + kFin + ") > ?2) "
    "ORDER BY creada DESC, id DESC LIMIT ?3";

const std::string kSelectActivas = std::string("SELECT COUNT(*) FROM invitaciones WHERE ") + kActiva;

const std::string kSelectBuscarSecreto =
    std::string("SELECT ") + kColumnas + " FROM invitaciones WHERE secreto = ?2 AND (" + kActiva + ")";

const std::string kSelectBuscarCodigo =
    std::string("SELECT ") + kColumnas + " FROM invitaciones WHERE codigo = ?2 AND (" + kActiva + ")";

const std::string kSelectHuellasLentas =
    std::string("SELECT huella_lenta, prueba_lenta, vence FROM invitaciones WHERE length(huella_lenta) = 32 AND"
                " length(prueba_lenta) = 32 AND (") +
    kActiva + ") ORDER BY creada DESC, id DESC LIMIT ?2";

std::optional<InvitacionGuardada> leida(Consulta& consulta) {
  const std::int64_t id = consulta.columna_entero(0);
  if (id < 1 || id > 4294967295ll) {
    return std::nullopt;
  }
  InvitacionGuardada inv;
  inv.id = static_cast<std::uint32_t>(id);
  if (!consulta.columna_bytes(1, inv.creador)) {
    return std::nullopt;
  }
  const std::int64_t creada = consulta.columna_entero(2);
  const std::int64_t vence = consulta.columna_entero(3);
  if (creada < 0 || vence < 0) {
    return std::nullopt;
  }
  inv.creada_ms = static_cast<std::uint64_t>(creada);
  inv.vence_ms = static_cast<std::uint64_t>(vence);
  const std::int64_t usos_max = consulta.columna_entero(4);
  if (usos_max < 0 || usos_max > 65535) {
    return std::nullopt;
  }
  inv.usos_maximos = static_cast<std::uint16_t>(usos_max);
  const std::int64_t usos = consulta.columna_entero(5);
  if (usos < 0) {
    return std::nullopt;
  }
  inv.usos = static_cast<std::uint16_t>(usos > 65535 ? 65535 : usos);
  inv.sin_contrasena = consulta.columna_entero(6) != 0;
  inv.temporal = consulta.columna_entero(7) != 0;
  inv.un_solo_uso = consulta.columna_entero(8) != 0;
  inv.anulada = consulta.columna_entero(9) != 0;
  ClaveDeUsuario usuario{};
  if (consulta.columna_bytes(10, usuario)) {
    inv.usada_por = usuario;
  }
  return inv;
}
}

std::vector<InvitacionGuardada> Base::invitaciones(std::uint64_t ahora_ms) {
  if (!es_su_hilo()) {
    return {};
  }
  const std::uint64_t a = std::min(ahora_ms, kMaximoMs);
  const std::uint64_t d = a < kMsPorDia ? 0 : a - kMsPorDia;
  Consulta consulta(base_, kSelectInvitaciones.c_str());
  consulta.entero(1, static_cast<std::int64_t>(a))
      .entero(2, static_cast<std::int64_t>(d))
      .entero(3, static_cast<std::int64_t>(protocolo::kMaximoInvitaciones));
  std::vector<InvitacionGuardada> resultado;
  int paso = SQLITE_ROW;
  while ((paso = consulta.paso()) == SQLITE_ROW) {
    auto inv = leida(consulta);
    if (inv) {
      resultado.push_back(std::move(*inv));
    }
  }
  if (paso != SQLITE_DONE) {
    return {};
  }
  return resultado;
}

CuentaDeInvitaciones Base::invitaciones_activas(std::uint64_t ahora_ms) {
  if (!es_su_hilo()) {
    return CuentaDeInvitaciones{};
  }
  const std::uint64_t a = std::min(ahora_ms, kMaximoMs);
  Consulta consulta(base_, kSelectActivas.c_str());
  consulta.entero(1, static_cast<std::int64_t>(a));
  if (consulta.paso() != SQLITE_ROW) {
    return CuentaDeInvitaciones{};
  }
  const std::int64_t total = consulta.columna_entero(0);
  if (total < 0) {
    return CuentaDeInvitaciones{};
  }
  return static_cast<std::size_t>(total);
}

std::optional<InvitacionGuardada> Base::buscar_invitacion(const std::array<std::uint8_t, 32>& hmac, bool es_codigo,
                                                          std::uint64_t ahora_ms) {
  if (!es_su_hilo()) {
    return std::nullopt;
  }
  const std::uint64_t a = std::min(ahora_ms, kMaximoMs);
  Consulta consulta(base_, es_codigo ? kSelectBuscarCodigo.c_str() : kSelectBuscarSecreto.c_str());
  consulta.entero(1, static_cast<std::int64_t>(a)).bytes(2, hmac);
  if (consulta.paso() != SQLITE_ROW) {
    return std::nullopt;
  }
  return leida(consulta);
}

std::vector<HuellaLentaGuardada> Base::huellas_lentas(std::uint64_t ahora_ms) {
  if (!es_su_hilo()) {
    return {};
  }
  const std::uint64_t a = std::min(ahora_ms, kMaximoMs);
  Consulta consulta(base_, kSelectHuellasLentas.c_str());
  consulta.entero(1, static_cast<std::int64_t>(a))
      .entero(2, static_cast<std::int64_t>(protocolo::kMaximoInvitaciones));
  std::vector<HuellaLentaGuardada> resultado;
  int paso = SQLITE_ROW;
  while ((paso = consulta.paso()) == SQLITE_ROW) {
    HuellaLentaGuardada h;
    if (!consulta.columna_bytes(0, h.huella_lenta)) {
      continue;
    }
    if (!consulta.columna_bytes(1, h.prueba)) {
      continue;
    }
    const std::int64_t vence = consulta.columna_entero(2);
    if (vence < 0) {
      continue;
    }
    h.vence_ms = static_cast<std::uint64_t>(vence);
    resultado.push_back(std::move(h));
  }
  if (paso != SQLITE_DONE) {
    return {};
  }
  return resultado;
}

}
