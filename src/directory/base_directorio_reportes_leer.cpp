#include "directory/base_directorio.h"

#include "common/utf.h"
#include "server/consulta.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ventrik::directorio {

namespace {
constexpr char kColumnasDeReporte[] =
    "SELECT numero, secreto, tipo, version, compilacion, cierre, estado, recibido, cambiado, texto, tecnicos, contacto, tamano, "
    "(typeof(secreto) = 'blob' AND length(secreto) = 32 AND typeof(tipo) = 'integer' AND typeof(version) = 'text' AND "
    "typeof(compilacion) = 'integer' AND typeof(cierre) = 'integer' AND typeof(estado) = 'integer' AND typeof(recibido) = 'integer' "
    "AND typeof(cambiado) = 'integer' AND typeof(texto) = 'text' AND typeof(tecnicos) IN ('blob', 'null') AND "
    "typeof(contacto) IN ('text', 'null') AND typeof(tamano) = 'integer') FROM reportes";

FilaDeReporte leer_fila(servidor::Consulta& consulta) {
  FilaDeReporte fila;
  fila.numero = static_cast<std::uint32_t>(consulta.columna_entero(0));

  if (consulta.columna_entero(13) == 0) {
    fila.danada = true;
    return fila;
  }

  const std::int64_t tipo = consulta.columna_entero(2);
  const std::int64_t compilacion = consulta.columna_entero(4);
  const std::int64_t estado = consulta.columna_entero(6);

  if ((tipo != 1 && tipo != 2) || (compilacion < 0 || compilacion > 2) ||
      (estado != 1 && estado != 2 && estado != 3)) {
    fila.danada = true;
    return fila;
  }

  fila.reporte.tipo = static_cast<std::uint8_t>(tipo);
  fila.reporte.compilacion = static_cast<std::uint8_t>(compilacion);
  fila.estado = static_cast<std::uint8_t>(estado);

  fila.reporte.version = consulta.columna_texto(3);
  fila.reporte.texto = consulta.columna_texto(9);
  const auto tecnicos = consulta.columna_blob(10);
  fila.reporte.tecnicos.assign(tecnicos.begin(), tecnicos.end());
  fila.reporte.contacto = consulta.columna_texto(11);

  if (!es_utf8_valido(fila.reporte.version) || !es_utf8_valido(fila.reporte.texto) ||
      !es_utf8_valido(fila.reporte.tecnicos) || !es_utf8_valido(fila.reporte.contacto)) {
    fila.danada = true;
    return fila;
  }

  const auto secreto = consulta.columna_blob(1);
  std::copy(secreto.begin(), secreto.end(), fila.reporte.secreto.begin());
  fila.reporte.cierre = consulta.columna_entero(5) != 0;
  fila.reporte.recibido = static_cast<std::uint64_t>(consulta.columna_entero(7));
  fila.cambiado = static_cast<std::uint64_t>(consulta.columna_entero(8));
  fila.reporte.tamano = static_cast<std::uint64_t>(consulta.columna_entero(12));
  return fila;
}
}

std::size_t BaseDirectorio::reportes_abiertos() {
  servidor::Consulta consulta(base_, "SELECT COUNT(*) FROM reportes WHERE estado < 3");
  if (consulta.paso() != SQLITE_ROW) {
    return 0;
  }
  return static_cast<std::size_t>(consulta.columna_entero(0));
}

std::vector<FilaDeReporte> BaseDirectorio::ultimos_abiertos(std::size_t tope) {
  std::vector<FilaDeReporte> filas;
  if (tope == 0) {
    return filas;
  }

  const std::string sql = std::string(kColumnasDeReporte) +
                          " WHERE estado < 3 ORDER BY recibido DESC, numero DESC LIMIT ?1";
  servidor::Consulta consulta(base_, sql.c_str());
  consulta.entero(1, static_cast<std::int64_t>(tope));

  while (consulta.paso() == SQLITE_ROW) {
    filas.push_back(leer_fila(consulta));
  }
  return filas;
}

std::optional<FilaDeReporte> BaseDirectorio::reporte(std::uint32_t numero) {
  const std::string sql = std::string(kColumnasDeReporte) + " WHERE numero = ?1";
  servidor::Consulta consulta(base_, sql.c_str());
  consulta.entero(1, static_cast<std::int64_t>(numero));

  if (consulta.paso() != SQLITE_ROW) {
    return std::nullopt;
  }
  return leer_fila(consulta);
}

std::size_t BaseDirectorio::marcar_reportes(std::uint32_t desde, std::uint32_t hasta,
                                            protocolo::EstadoDeReporte estado, std::uint64_t ahora_ms) {
  if ((estado != protocolo::EstadoDeReporte::visto && estado != protocolo::EstadoDeReporte::resuelto) ||
      hasta < desde) {
    return 0;
  }

  servidor::Consulta consulta(
      base_,
      "UPDATE reportes SET estado = ?1, cambiado = ?2, contacto = CASE WHEN ?1 = 3 THEN NULL ELSE contacto END "
      "WHERE numero BETWEEN ?3 AND ?4 AND estado < ?1");
  consulta.entero(1, static_cast<std::int64_t>(estado));
  consulta.entero(2, static_cast<std::int64_t>(ahora_ms / 3600000 * 3600000));
  consulta.entero(3, desde);
  consulta.entero(4, hasta);

  if (consulta.paso() != SQLITE_DONE) {
    return 0;
  }
  return static_cast<std::size_t>(sqlite3_changes(base_));
}

}
