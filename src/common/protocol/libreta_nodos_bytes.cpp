#include "common/protocol/libreta_nodos.h"
#include "common/protocol/caminos.h"
#include <algorithm>

namespace ventrik::protocolo {

static void escribir_lista(Escritor& escritor, const std::vector<Nodo>& nodos) {
  escritor.escribir_u16(static_cast<std::uint16_t>(nodos.size()));
  for (const auto& nodo : nodos) {
    escritor.escribir_bytes(nodo.id);
    escribir_direccion(escritor, nodo.direccion);
    escritor.escribir_u64(nodo.visto);
  }
}

void escribir_libreta(Escritor& escritor, const LibretaDeNodos& libreta) {
  if (libreta.activos.size() > kMaximoNodosEnLibreta ||
      libreta.espera.size() > kMaximoNodosEnEspera) {
    escritor.marcar_error();
    return;
  }
  escribir_lista(escritor, libreta.activos);
  escribir_lista(escritor, libreta.espera);
}

static void leer_lista(Lector& lector, LibretaDeNodos& libreta, std::size_t tope) {
  const std::uint16_t cantidad = lector.leer_u16();
  if (cantidad > static_cast<std::uint16_t>(tope)) {
    lector.marcar_error();
    return;
  }
  for (std::uint16_t i = 0; i < cantidad; ++i) {
    const auto bytes = lector.leer_bytes(32);
    if (bytes.size() < 32) {
      lector.marcar_error();
      return;
    }
    Nodo nodo{};
    std::copy(bytes.begin(), bytes.end(), nodo.id.begin());
    leer_direccion(lector, nodo.direccion);
    nodo.visto = lector.leer_u64();
    if (!lector.ok()) {
      return;
    }
    anotar_nodo(libreta, nodo.id, nodo.direccion, nodo.visto);
  }
}

void leer_libreta(Lector& lector, LibretaDeNodos& libreta) {
  libreta.activos.clear();
  libreta.espera.clear();
  leer_lista(lector, libreta, kMaximoNodosEnLibreta);
  if (lector.ok()) {
    leer_lista(lector, libreta, kMaximoNodosEnEspera);
  }
  if (!lector.ok()) {
    libreta.activos.clear();
    libreta.espera.clear();
  }
}

}
