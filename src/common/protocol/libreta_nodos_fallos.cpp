#include "common/protocol/libreta_nodos.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ventrik::protocolo {

namespace {

std::size_t indice_en(const std::vector<Nodo>& nodos, const cifrado::Huella::Bytes& id) {
  for (std::size_t i = 0; i < nodos.size(); ++i) {
    if (nodos[i].id == id) {
      return i;
    }
  }
  return nodos.size();
}

std::size_t ultimo_en_espera_de_la_cubeta(const LibretaDeNodos& libreta,
                                          const cifrado::Huella::Bytes& id) {
  const std::size_t cubeta = cubeta_de(libreta.propia, id);
  std::size_t encontrado = libreta.espera.size();
  for (std::size_t i = 0; i < libreta.espera.size(); ++i) {
    if (cubeta_de(libreta.propia, libreta.espera[i].id) == cubeta) {
      encontrado = i;
    }
  }
  return encontrado;
}

bool mas_cerca(const Nodo& a, const Nodo& b, const cifrado::Huella::Bytes& id) {
  for (std::size_t i = 0; i < id.size(); ++i) {
    const std::uint8_t distancia_a = static_cast<std::uint8_t>(a.id[i] ^ id[i]);
    const std::uint8_t distancia_b = static_cast<std::uint8_t>(b.id[i] ^ id[i]);
    if (distancia_a != distancia_b) {
      return distancia_a < distancia_b;
    }
  }
  return false;
}

}

void anotar_fallo(LibretaDeNodos& libreta, const cifrado::Huella::Bytes& id) {
  const std::size_t en_espera = indice_en(libreta.espera, id);
  if (en_espera < libreta.espera.size()) {
    libreta.espera.erase(libreta.espera.begin() + static_cast<std::ptrdiff_t>(en_espera));
    return;
  }

  const std::size_t en_activos = indice_en(libreta.activos, id);
  if (en_activos == libreta.activos.size()) {
    return;
  }

  Nodo& nodo = libreta.activos[en_activos];
  if (nodo.fallos < 255) {
    ++nodo.fallos;
  }
  if (nodo.fallos < kFallosParaSacarNodo) {
    return;
  }

  const std::size_t reemplazo = ultimo_en_espera_de_la_cubeta(libreta, id);
  if (reemplazo == libreta.espera.size()) {
    return;
  }

  const Nodo copia = libreta.espera[reemplazo];
  libreta.espera.erase(libreta.espera.begin() + static_cast<std::ptrdiff_t>(reemplazo));
  libreta.activos.erase(libreta.activos.begin() + static_cast<std::ptrdiff_t>(en_activos));
  libreta.activos.push_back(copia);
}

std::vector<Nodo> nodos_mas_cercanos(const LibretaDeNodos& libreta, const cifrado::Huella::Bytes& id,
                                     std::size_t cuantos) {
  std::vector<Nodo> nodos = libreta.activos;
  std::sort(nodos.begin(), nodos.end(),
            [&id](const Nodo& a, const Nodo& b) { return mas_cerca(a, b, id); });
  if (nodos.size() > cuantos) {
    nodos.resize(cuantos);
  }
  return nodos;
}

}
