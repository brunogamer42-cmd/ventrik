#include "directory/base_directorio.h"

#include <algorithm>
#include <sqlite3.h>

#include "common/plegado.h"
#include "common/utf.h"
#include "server/consulta.h"

namespace ventrik::directorio {

namespace {

bool misma_huella(gsl::span<const std::uint8_t> uno, const cifrado::Huella::Bytes& dos) {
  return std::equal(uno.begin(), uno.end(), dos.begin(), dos.end());
}
}

bool BaseDirectorio::anotar_nombres(gsl::span<const NombreConocido> nombres, std::uint64_t ahora_ms) {
  if (nombres.empty()) {
    return true;
  }

  if (!servidor::ejecutar(base_, "BEGIN")) {
    return false;
  }

  bool fallo_por_lleno = false;

  for (const NombreConocido& nombre_info : nombres) {
    std::string forma = a_utf8(plegar(nombre_info.nombre).forma_de_letras);
    if (forma.empty()) {
      continue;
    }

    bool existe = false;
    bool ignorar = false;

    {
      servidor::Consulta consulta(base_, "SELECT nombre, huella, visto FROM nombres WHERE forma=?1");
      consulta.texto(1, forma);
      int resultado = consulta.paso();
      if (resultado != SQLITE_ROW && resultado != SQLITE_DONE) {
        servidor::ejecutar(base_, "ROLLBACK");
        return false;
      }
      if (resultado == SQLITE_ROW) {
        existe = true;
        std::string nombre_guardado = consulta.columna_texto(0);
        auto huella_guardada = consulta.columna_blob(1);
        std::int64_t visto = consulta.columna_entero(2);

        bool es_viejo = (ahora_ms > static_cast<std::uint64_t>(visto)) &&
                        (ahora_ms - static_cast<std::uint64_t>(visto) > kMsNombreConocido);
        const std::wstring base_guardada = plegar(nombre_guardado).base;
        const std::wstring base_nueva = plegar(nombre_info.nombre).base;
        bool nuevo_gana = (mezcla_alfabetos(base_guardada) && !mezcla_alfabetos(base_nueva)) ||
                          (cero_disfrazado(base_guardada) && !cero_disfrazado(base_nueva));

        if (!misma_huella(huella_guardada, nombre_info.huella) && !es_viejo && !nuevo_gana) {
          ignorar = true;
        }
      }
    }

    if (ignorar) {
      continue;
    }

    if (!existe) {
      servidor::Consulta contador(base_, "SELECT COUNT(*) FROM nombres");
      int resultado = contador.paso();
      if (resultado != SQLITE_ROW) {
        servidor::ejecutar(base_, "ROLLBACK");
        return false;
      }
      std::int64_t total = contador.columna_entero(0);
      if (total >= static_cast<std::int64_t>(kMaximoNombresConocidos)) {
        servidor::Consulta mas_viejo(base_, "SELECT forma, visto FROM nombres ORDER BY visto LIMIT 1");
        int res_viejo = mas_viejo.paso();
        if (res_viejo != SQLITE_ROW) {
          servidor::ejecutar(base_, "ROLLBACK");
          return false;
        }
        std::string forma_vieja = mas_viejo.columna_texto(0);
        std::int64_t visto_viejo = mas_viejo.columna_entero(1);
        bool es_viejo = (ahora_ms > static_cast<std::uint64_t>(visto_viejo)) &&
                        (ahora_ms - static_cast<std::uint64_t>(visto_viejo) > kMsNombreConocido);
        if (!es_viejo) {
          fallo_por_lleno = true;
          continue;
        }
        servidor::Consulta borrar(base_, "DELETE FROM nombres WHERE forma=?1");
        borrar.texto(1, forma_vieja);
        int res_borrar = borrar.paso();
        if (res_borrar != SQLITE_DONE) {
          servidor::ejecutar(base_, "ROLLBACK");
          return false;
        }
      }
    }

    {
      servidor::Consulta borrar_huella(base_, "DELETE FROM nombres WHERE huella=?1 AND forma<>?2");
      borrar_huella.bytes(1, gsl::span<const std::uint8_t>(nombre_info.huella.data(), nombre_info.huella.size()));
      borrar_huella.texto(2, forma);
      int resultado = borrar_huella.paso();
      if (resultado != SQLITE_DONE) {
        servidor::ejecutar(base_, "ROLLBACK");
        return false;
      }
    }

    {
      servidor::Consulta insertar(base_,
        "INSERT OR REPLACE INTO nombres(forma, nombre, huella, visto) VALUES(?1,?2,?3,?4)");
      insertar.texto(1, forma);
      insertar.texto(2, nombre_info.nombre);
      insertar.bytes(3, gsl::span<const std::uint8_t>(nombre_info.huella.data(), nombre_info.huella.size()));
      insertar.entero(4, static_cast<std::int64_t>(ahora_ms));
      int resultado = insertar.paso();
      if (resultado != SQLITE_DONE) {
        servidor::ejecutar(base_, "ROLLBACK");
        return false;
      }
    }
  }

  if (!servidor::ejecutar(base_, "COMMIT")) {
    servidor::ejecutar(base_, "ROLLBACK");
    return false;
  }

  return !fallo_por_lleno;
}

std::size_t BaseDirectorio::borrar_nombres_viejos(std::uint64_t ahora_ms) {
  if (ahora_ms <= kMsNombreConocido) {
    return 0;
  }
  std::uint64_t limite = ahora_ms - kMsNombreConocido;
  servidor::Consulta consulta(base_, "DELETE FROM nombres WHERE visto < ?1");
  consulta.entero(1, static_cast<std::int64_t>(limite));
  int resultado = consulta.paso();
  if (resultado != SQLITE_DONE) {
    return 0;
  }
  return static_cast<std::size_t>(sqlite3_changes(base_));
}

}
