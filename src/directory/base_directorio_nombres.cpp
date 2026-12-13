#include "directory/base_directorio.h"

#include <algorithm>
#include <sqlite3.h>

#include "common/plegado.h"
#include "common/utf.h"
#include "server/consulta.h"

namespace ventrik::directorio {

VeredictoDeNombre BaseDirectorio::revisar_nombre(std::string_view nombre, const cifrado::Huella::Bytes& huella, std::uint64_t ahora_ms) {
  const Plegado plegado_entrante = plegar(nombre);
  const std::string forma = a_utf8(plegado_entrante.forma_de_letras);
  if (forma.empty()) {
    return VeredictoDeNombre::libre;
  }

  servidor::Consulta consulta(base_, "SELECT huella, visto, nombre FROM nombres WHERE forma = ?1");
  consulta.texto(1, forma);
  const int resultado = consulta.paso();

  if (resultado == SQLITE_DONE) {
    return VeredictoDeNombre::libre;
  }
  if (resultado != SQLITE_ROW) {
    return VeredictoDeNombre::error;
  }

  const gsl::span<const std::uint8_t> huella_guardada = consulta.columna_blob(0);
  const std::int64_t visto = consulta.columna_entero(1);
  const std::string nombre_guardado = consulta.columna_texto(2);

  if (std::equal(huella.begin(), huella.end(), huella_guardada.begin(), huella_guardada.end())) {
    return VeredictoDeNombre::mismo;
  }

  const std::uint64_t visto_u = static_cast<std::uint64_t>(visto);
  if (ahora_ms > visto_u && ahora_ms - visto_u > kMsNombreConocido) {
    return VeredictoDeNombre::libre;
  }

  const Plegado plegado_guardado = plegar(nombre_guardado);
  if ((mezcla_alfabetos(plegado_guardado.base) && !mezcla_alfabetos(plegado_entrante.base)) ||
      (cero_disfrazado(plegado_guardado.base) && !cero_disfrazado(plegado_entrante.base))) {
    return VeredictoDeNombre::gana_al_imitador;
  }

  return VeredictoDeNombre::imita_a_otro;
}

}
