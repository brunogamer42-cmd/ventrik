#include "directory/base_directorio.h"
#include "server/consulta.h"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace ventrik::directorio {

std::optional<std::uint32_t> BaseDirectorio::buscar_reporte(const SecretoDeReporte& secreto) {
  servidor::Consulta consulta(base_, "SELECT numero FROM reportes WHERE secreto = ?1");
  consulta.bytes(1, gsl::span<const std::uint8_t>(secreto.data(), secreto.size()));
  if (consulta.paso() != SQLITE_ROW) {
    return std::nullopt;
  }
  return static_cast<std::uint32_t>(consulta.columna_entero(0));
}

ResultadoDeGuardar BaseDirectorio::guardar_reporte(const ReporteDelBuzon& reporte) {
  if (!servidor::ejecutar(base_, "BEGIN IMMEDIATE")) {
    return ResultadoDeGuardar{};
  }

  bool error = false;
  bool existe = false;
  std::uint32_t numero_existe = 0;
  {
    servidor::Consulta consulta(base_, "SELECT numero FROM reportes WHERE secreto = ?1");
    consulta.bytes(1, gsl::span<const std::uint8_t>(reporte.secreto.data(), reporte.secreto.size()));
    const int paso = consulta.paso();
    if (paso == SQLITE_ROW) {
      existe = true;
      numero_existe = static_cast<std::uint32_t>(consulta.columna_entero(0));
    } else if (paso != SQLITE_DONE) {
      error = true;
    }
  }
  if (error) {
    servidor::ejecutar(base_, "ROLLBACK");
    return ResultadoDeGuardar{};
  }
  if (existe) {
    servidor::ejecutar(base_, "ROLLBACK");
    return ResultadoDeGuardar{AlGuardar::ya_estaba, numero_existe};
  }

  while (true) {
    bool lleno = false;
    error = false;
    {
      servidor::Consulta medida(base_, "SELECT COUNT(*), COALESCE(SUM(tamano), 0) FROM reportes");
      if (medida.paso() != SQLITE_ROW) {
        error = true;
      } else {
        const auto cantidad = static_cast<std::uint64_t>(medida.columna_entero(0));
        const auto bytes = static_cast<std::uint64_t>(medida.columna_entero(1));
        lleno = cantidad + 1 > kMaximoReportes || bytes + reporte.tamano > kMaximoBytesDeReportes;
      }
    }
    if (error) {
      servidor::ejecutar(base_, "ROLLBACK");
      return ResultadoDeGuardar{};
    }
    if (!lleno) {
      break;
    }
    if (!servidor::ejecutar(
            base_, "DELETE FROM reportes WHERE numero = (SELECT MIN(numero) FROM reportes WHERE estado = 3)")) {
      servidor::ejecutar(base_, "ROLLBACK");
      return ResultadoDeGuardar{};
    }
    if (sqlite3_changes(base_) == 0) {
      servidor::ejecutar(base_, "ROLLBACK");
      return ResultadoDeGuardar{AlGuardar::lleno, 0};
    }
  }

  bool conflicto = false;
  std::uint32_t nuevo_numero = 0;
  {
    servidor::Consulta insert(base_,
                              "INSERT INTO reportes(secreto, tipo, version, compilacion, cierre, estado, recibido, "
                              "cambiado, texto, tecnicos, contacto, tamano) "
                              "VALUES(?1, ?2, ?3, ?4, ?5, 1, ?6, ?7, ?8, ?9, ?10, ?11)");
    insert.bytes(1, gsl::span<const std::uint8_t>(reporte.secreto.data(), reporte.secreto.size()));
    insert.entero(2, static_cast<std::int64_t>(reporte.tipo));
    insert.texto(3, reporte.version);
    insert.entero(4, static_cast<std::int64_t>(reporte.compilacion));
    insert.entero(5, reporte.cierre ? 1 : 0);
    insert.entero(6, static_cast<std::int64_t>(reporte.recibido));
    insert.entero(7, static_cast<std::int64_t>(reporte.recibido));
    insert.texto(8, reporte.texto);
    if (!reporte.tecnicos.empty()) {
      insert.bytes(9, gsl::span<const std::uint8_t>(
                          reinterpret_cast<const std::uint8_t*>(reporte.tecnicos.data()),
                          reporte.tecnicos.size()));
    }
    if (!reporte.contacto.empty()) {
      insert.texto(10, reporte.contacto);
    }
    insert.entero(11, static_cast<std::int64_t>(reporte.tamano));
    const int paso = insert.paso();
    if (paso == SQLITE_DONE) {
      nuevo_numero = static_cast<std::uint32_t>(sqlite3_last_insert_rowid(base_));
    } else if (paso == SQLITE_CONSTRAINT) {
      conflicto = true;
    } else {
      error = true;
    }
  }
  if (error) {
    servidor::ejecutar(base_, "ROLLBACK");
    return ResultadoDeGuardar{};
  }
  if (conflicto) {
    servidor::ejecutar(base_, "ROLLBACK");
    const std::optional<std::uint32_t> hallado = buscar_reporte(reporte.secreto);
    return ResultadoDeGuardar{AlGuardar::ya_estaba, hallado.value_or(0)};
  }
  if (!servidor::ejecutar(base_, "COMMIT")) {
    servidor::ejecutar(base_, "ROLLBACK");
    return ResultadoDeGuardar{};
  }
  return ResultadoDeGuardar{AlGuardar::guardado, nuevo_numero};
}

std::vector<protocolo::EstadoDeUnReporte> BaseDirectorio::estados_de_reportes(
    gsl::span<const SecretoDeReporte> secretos) {
  std::vector<protocolo::EstadoDeUnReporte> resultado;
  for (const SecretoDeReporte& secreto : secretos) {
    servidor::Consulta consulta(base_, "SELECT numero, estado, tipo FROM reportes WHERE secreto = ?1");
    consulta.bytes(1, gsl::span<const std::uint8_t>(secreto.data(), secreto.size()));
    if (consulta.paso() != SQLITE_ROW) {
      continue;
    }
    protocolo::EstadoDeUnReporte estado;
    estado.numero = static_cast<std::uint32_t>(consulta.columna_entero(0));
    const std::uint8_t codigo = static_cast<std::uint8_t>(consulta.columna_entero(1));
    estado.tipo = static_cast<std::uint8_t>(consulta.columna_entero(2));
    switch (codigo) {
      case 1: estado.estado = protocolo::EstadoDeReporte::nuevo; break;
      case 2: estado.estado = protocolo::EstadoDeReporte::visto; break;
      case 3: estado.estado = protocolo::EstadoDeReporte::resuelto; break;
      default: estado.estado = protocolo::EstadoDeReporte::desconocido; break;
    }
    resultado.push_back(estado);
  }
  return resultado;
}

}
