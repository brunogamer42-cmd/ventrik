#include "common/plegado.h"
#include "common/textos.h"

#include <algorithm>
#include <string>
#include <vector>

namespace ventrik {

bool es_nombre_de_fabrica(std::string_view nombre) {
  const std::wstring forma = plegar(nombre).forma;
  if (forma.empty()) {
    return false;
  }
  static const std::vector<std::wstring> formas_de_fabrica = [] {
    std::vector<std::wstring> formas;
    const std::size_t cantidad = cantidad_idiomas();
    formas.reserve(cantidad);
    for (std::size_t i = 0; i < cantidad; ++i) {
      formas.push_back(plegar(texto(Idioma{i}, Clave::servidor_nombre_de_fabrica)).forma);
    }
    return formas;
  }();
  return std::find(formas_de_fabrica.begin(), formas_de_fabrica.end(), forma) != formas_de_fabrica.end();
}

}
