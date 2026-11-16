#include "server/base.h"

#include <algorithm>

#include <sqlite3.h>

#include "server/consulta.h"

namespace ventrik::servidor {
std::optional<std::uint32_t> Base::crear_invitacion(const InvitacionNueva& nueva, std::uint64_t ahora_ms) {
  if (!es_su_hilo()) {
    return std::nullopt;
  }
  const std::uint64_t a = std::min(ahora_ms, kMaximoMs);
  const std::optional<std::size_t> activas = invitaciones_activas(a);
  if (!activas || *activas >= protocolo::kMaximoInvitaciones || (nueva.vence_ms != 0 && nueva.vence_ms <= a) ||
      nueva.creada_ms > kMaximoMs || nueva.vence_ms > kMaximoMs) {
    return std::nullopt;
  }
  if (!correr(Sentencia::marcar)) {
    return std::nullopt;
  }
  bool insertado = false;
  {
    Consulta c(base_,
               "INSERT INTO invitaciones(secreto, codigo, creador, creada, vence, usos_maximos, sin_contrasena, temporal,"
               " un_solo_uso, huella_lenta, prueba_lenta) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11)");
    c.bytes(1, nueva.secreto);
    if (nueva.codigo) {
      c.bytes(2, *nueva.codigo);
    }
    c.bytes(3, nueva.creador)
        .entero(4, static_cast<std::int64_t>(nueva.creada_ms))
        .entero(5, static_cast<std::int64_t>(nueva.vence_ms))
        .entero(6, nueva.un_solo_uso ? 1 : static_cast<std::int64_t>(nueva.usos_maximos))
        .entero(7, nueva.sin_contrasena ? 1 : 0)
        .entero(8, nueva.temporal ? 1 : 0)
        .entero(9, nueva.un_solo_uso ? 1 : 0);
    if (nueva.huella_lenta) {
      c.bytes(10, *nueva.huella_lenta);
      c.bytes(11, nueva.prueba_lenta);
    }
    insertado = c.paso() == SQLITE_DONE;
  }
  const sqlite3_int64 id = sqlite3_last_insert_rowid(base_);
  if (!insertado || id < 1 || id > 4294967295ll || !correr(Sentencia::soltar)) {
    correr(Sentencia::volver);
    correr(Sentencia::soltar);
    return std::nullopt;
  }
  return static_cast<std::uint32_t>(id);
}

bool Base::anular_invitacion(std::uint32_t id, std::uint64_t ahora_ms) {
  if (!es_su_hilo()) {
    return false;
  }
  const std::uint64_t cuando = std::max<std::uint64_t>(std::min(ahora_ms, kMaximoMs), 1);
  Consulta c(base_, "UPDATE invitaciones SET anulada = ?2 WHERE id = ?1 AND anulada = 0");
  c.entero(1, static_cast<std::int64_t>(id)).entero(2, static_cast<std::int64_t>(cuando));
  return c.paso() == SQLITE_DONE && sqlite3_changes(base_) == 1;
}

ResultadoDeUso Base::usar_invitacion(const std::array<std::uint8_t, 32>& hmac, bool es_codigo,
                                     const ClaveDeUsuario& quien, std::uint64_t ahora_ms) {
  if (!es_su_hilo() || !correr(Sentencia::marcar)) {
    return ResultadoDeUso{};
  }
  const auto deshacer = [this] {
    correr(Sentencia::volver);
    correr(Sentencia::soltar);
  };
  const std::uint64_t a = std::min(ahora_ms, kMaximoMs);
  ResultadoDeUso leido{UsoDeInvitacion::no_existe, 0, false, false};
  std::int64_t vence = 0;
  std::int64_t usos_max = 0;
  std::int64_t usos = 0;
  int paso = SQLITE_DONE;
  {
    Consulta c(base_, es_codigo ? "SELECT id, vence, usos_maximos, usos, anulada, sin_contrasena, temporal, un_solo_uso"
                                  " FROM invitaciones WHERE codigo = ?1"
                                : "SELECT id, vence, usos_maximos, usos, anulada, sin_contrasena, temporal, un_solo_uso"
                                  " FROM invitaciones WHERE secreto = ?1");
    c.bytes(1, hmac);
    paso = c.paso();
    if (paso == SQLITE_ROW && c.columna_entero(4) != 0) {
      leido.uso = UsoDeInvitacion::gastada;
    } else if (paso == SQLITE_ROW) {
      const std::int64_t id = c.columna_entero(0);
      usos_max = c.columna_entero(2);
      usos = c.columna_entero(3);
      if (id >= 1 && id <= 4294967295ll && usos_max >= 0 && usos_max <= 65535 && usos >= 0) {
        leido = ResultadoDeUso{UsoDeInvitacion::usada, static_cast<std::uint32_t>(id),
                               c.columna_entero(5) != 0, c.columna_entero(6) != 0};
        vence = c.columna_entero(1);
      }
    }
  }
  if (paso != SQLITE_ROW && paso != SQLITE_DONE) {
    deshacer();
    return ResultadoDeUso{};
  }
  if (leido.uso == UsoDeInvitacion::usada && vence != 0 && vence <= static_cast<std::int64_t>(a)) {
    leido.uso = UsoDeInvitacion::vencida;
  } else if (leido.uso == UsoDeInvitacion::usada && usos_max != 0 && usos >= usos_max) {
    leido.uso = UsoDeInvitacion::gastada;
  }
  if (leido.uso != UsoDeInvitacion::usada) {
    if (!correr(Sentencia::soltar)) {
      deshacer();
    }
    return leido;
  }
  bool bien = false;
  {
    Consulta u(base_,
               "UPDATE invitaciones SET usos = usos + 1, anulada = IIF(un_solo_uso <> 0, ?2, anulada) WHERE id = ?1"
               " AND anulada = 0 AND (usos_maximos = 0 OR usos < usos_maximos)");
    u.entero(1, static_cast<std::int64_t>(leido.id)).entero(2, static_cast<std::int64_t>(std::max<std::uint64_t>(a, 1)));
    bien = u.paso() == SQLITE_DONE && sqlite3_changes(base_) == 1;
  }
  if (bien) {
    Consulta ins(base_, "INSERT INTO usos_de_invitaciones(invitacion, usuario, cuando) VALUES (?1, ?2, ?3)");
    ins.entero(1, static_cast<std::int64_t>(leido.id)).bytes(2, quien).entero(3, static_cast<std::int64_t>(a));
    bien = ins.paso() == SQLITE_DONE;
  }
  if (bien) {
    Consulta b(base_,
               "DELETE FROM usos_de_invitaciones WHERE invitacion = ?1 AND rowid NOT IN (SELECT rowid FROM"
               " usos_de_invitaciones WHERE invitacion = ?1 ORDER BY rowid DESC LIMIT 100)");
    b.entero(1, static_cast<std::int64_t>(leido.id));
    bien = b.paso() == SQLITE_DONE;
  }
  if (!bien || !correr(Sentencia::soltar)) {
    deshacer();
    return ResultadoDeUso{};
  }
  return leido;
}

std::size_t Base::borrar_invitaciones_vencidas(std::uint64_t ahora_ms) {
  if (!es_su_hilo() || !correr(Sentencia::marcar)) {
    return 0;
  }
  const std::uint64_t a = std::min(ahora_ms, kMaximoMs);
  const std::uint64_t d = a < kMsPorDia ? 0 : a - kMsPorDia;
  std::size_t cantidad = 0;
  bool bien = false;
  {
    Consulta b(base_,
               "DELETE FROM invitaciones WHERE NOT (anulada = 0 AND (vence = 0 OR vence > ?1) AND (usos_maximos = 0 OR"
               " usos < usos_maximos)) AND (CASE WHEN anulada <> 0 THEN anulada WHEN usos_maximos <> 0 AND usos >="
               " usos_maximos THEN IFNULL((SELECT MAX(cuando) FROM usos_de_invitaciones WHERE invitacion ="
               " invitaciones.id), creada) ELSE vence END) <= ?2");
    b.entero(1, static_cast<std::int64_t>(a)).entero(2, static_cast<std::int64_t>(d));
    bien = b.paso() == SQLITE_DONE;
    cantidad = bien ? static_cast<std::size_t>(sqlite3_changes(base_)) : 0;
  }
  if (bien) {
    Consulta l(base_, "DELETE FROM usos_de_invitaciones WHERE invitacion NOT IN (SELECT id FROM invitaciones)");
    bien = l.paso() == SQLITE_DONE;
  }
  if (!bien || !correr(Sentencia::soltar)) {
    correr(Sentencia::volver);
    correr(Sentencia::soltar);
    return 0;
  }
  return cantidad;
}

bool Base::devolver_invitacion(std::uint32_t id, const ClaveDeUsuario& quien) {
  if (!es_su_hilo() || !correr(Sentencia::marcar)) {
    return false;
  }
  bool bien = false;
  {
    Consulta u(base_,
               "UPDATE invitaciones SET usos = usos - 1, anulada = IIF(un_solo_uso <> 0, 0, anulada) WHERE id = ?1"
               " AND usos > 0");
    u.entero(1, static_cast<std::int64_t>(id));
    bien = u.paso() == SQLITE_DONE && sqlite3_changes(base_) == 1;
  }
  if (bien) {
    Consulta d(base_,
               "DELETE FROM usos_de_invitaciones WHERE rowid = (SELECT MAX(rowid) FROM usos_de_invitaciones WHERE"
               " invitacion = ?1 AND usuario = ?2)");
    d.entero(1, static_cast<std::int64_t>(id)).bytes(2, quien);
    bien = d.paso() == SQLITE_DONE;
  }
  if (!bien || !correr(Sentencia::soltar)) {
    correr(Sentencia::volver);
    correr(Sentencia::soltar);
    return false;
  }
  return true;
}
}
