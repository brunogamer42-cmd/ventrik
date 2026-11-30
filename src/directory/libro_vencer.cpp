#include "directory/libro.h"

#include <optional>
#include <vector>

namespace ventrik::directorio {

std::vector<Huella> Libro::vencer(Instante ahora) {
  std::vector<Huella> vencidas;
  for (auto it = por_vencer_.begin(); it != por_vencer_.end() && it->first <= ahora; ++it) {
    vencidas.push_back(it->second);
  }
  for (const auto& huella : vencidas) {
    auto ficha = fichas_.find(huella);
    if (ficha != fichas_.end()) {
      sacar(ficha);
    }
  }
  return vencidas;
}

std::optional<Instante> Libro::proximo_vencimiento() const {
  if (por_vencer_.empty()) {
    return std::nullopt;
  }
  return por_vencer_.begin()->first;
}

std::optional<Instante> Libro::proxima_comprobacion() const {
  if (por_revisar_.empty()) {
    return std::nullopt;
  }
  return por_revisar_.begin()->first;
}

}
