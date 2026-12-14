#include "common/protocol/nodo_mensajes.h"

#include <algorithm>
#include <cstdint>
#include <utility>

namespace ventrik::protocolo {

void escribir(Escritor& escritor, const NodoPedirFichas& mensaje) {
  if (mensaje.huellas.empty() || mensaje.huellas.size() > kMaximoFichasPorPedido) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u8(static_cast<std::uint8_t>(mensaje.huellas.size()));
  for (const auto& huella : mensaje.huellas) {
    escritor.escribir_bytes(huella);
  }
}

void leer(Lector& lector, NodoPedirFichas& mensaje) {
  mensaje = NodoPedirFichas{};
  const std::uint8_t n = lector.leer_u8();
  if (!lector.ok() || n == 0 || n > kMaximoFichasPorPedido) {
    lector.marcar_error();
    mensaje = NodoPedirFichas{};
    return;
  }
  for (std::uint8_t i = 0; i < n; ++i) {
    const auto bytes = lector.leer_bytes(32);
    if (bytes.size() != 32) {
      lector.marcar_error();
      mensaje = NodoPedirFichas{};
      return;
    }
    cifrado::Huella::Bytes huella{};
    std::copy(bytes.begin(), bytes.end(), huella.begin());
    mensaje.huellas.push_back(huella);
  }
  if (!lector.terminado()) {
    lector.marcar_error();
    mensaje = NodoPedirFichas{};
  }
}

void escribir(Escritor& escritor, const NodoFichas& mensaje) {
  if (mensaje.fichas.size() > kMaximoFichasPorPedido) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u8(static_cast<std::uint8_t>(mensaje.fichas.size()));
  for (const auto& ficha : mensaje.fichas) {
    escribir_ficha_firmada(escritor, ficha);
  }
  if (escritor.datos().size() > kMaximoCuerpoNodo) {
    escritor.marcar_error();
  }
}

void leer(Lector& lector, NodoFichas& mensaje) {
  mensaje = NodoFichas{};
  if (lector.restante() > kMaximoCuerpoNodo) {
    lector.marcar_error();
    mensaje = NodoFichas{};
    return;
  }
  const std::uint8_t n = lector.leer_u8();
  if (!lector.ok() || n > kMaximoFichasPorPedido) {
    lector.marcar_error();
    mensaje = NodoFichas{};
    return;
  }
  for (std::uint8_t i = 0; i < n; ++i) {
    FichaFirmada ficha;
    leer_ficha_firmada(lector, ficha);
    if (!lector.ok()) {
      lector.marcar_error();
      mensaje = NodoFichas{};
      return;
    }
    mensaje.fichas.push_back(std::move(ficha));
  }
  if (!lector.terminado()) {
    lector.marcar_error();
    mensaje = NodoFichas{};
  }
}

}
