#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include <gsl/gsl>

#include "common/protocol/ping_publico.h"
#include "common/protocol/relay.h"

using namespace ventrik::protocolo;

namespace {

template <typename Datos>
bool iguales(const Datos& a, gsl::span<const std::uint8_t> b) {
  return std::equal(a.begin(), a.end(), b.begin(), b.end());
}

void exigir(bool condicion) {
  if (!condicion) {
    std::abort();
  }
}

void probar_ping(gsl::span<const std::uint8_t> datos) {
  const auto ping = leer_ping_publico(datos);
  const auto pong = leer_pong_publico(datos);
  exigir(!(ping && pong));
  if (ping) {
    exigir(*ping != 0);
    exigir(datos.size() == kBytesPingPublico);
    exigir(iguales(armar_ping_publico(*ping), datos));
    exigir(!leer_control_udp(datos));
    const auto respuesta = armar_pong_publico(*ping);
    exigir(respuesta.size() < datos.size());
    const auto vuelta = leer_pong_publico(respuesta);
    exigir(vuelta && *vuelta == *ping);
  }
  if (pong) {
    exigir(*pong != 0);
    exigir(datos.size() == kBytesPongPublico);
    exigir(iguales(armar_pong_publico(*pong), datos));
    exigir(!leer_control_udp(datos));
    const auto vuelta = leer_ping_publico(armar_ping_publico(*pong));
    exigir(vuelta && *vuelta == *pong);
  }
  if (const auto control = leer_control_udp(datos)) {
    exigir(!ping && !pong);
  }
}

void probar_comprobacion(gsl::span<const std::uint8_t> datos) {
  if (const auto pedido = leer_pedido_de_comprobacion(datos)) {
    exigir(datos.size() == kBytesPedidoDeComprobacion);
    exigir(datos[0] == kSaludoComprobacion);
    exigir(clase_de_saludo(datos[0]) == ClaseDeSaludo::comprobacion);
    exigir(iguales(armar_pedido_de_comprobacion(*pedido), datos));
  }
  if (const auto firma = leer_respuesta_de_comprobacion(datos)) {
    exigir(datos.size() <= kMaximoBytesRespuestaDeComprobacion);
    exigir(datos.size() == firma->size() + 3);
    exigir(firma->size() >= 8);
    exigir(iguales(armar_respuesta_de_comprobacion(*firma), datos));
  }
}

void probar_respuesta_armada(gsl::span<const std::uint8_t> datos) {
  const auto respuesta = armar_respuesta_de_comprobacion(datos);
  if (respuesta.empty()) {
    exigir(datos.size() < 8 || datos.size() > kMaximoBytesRespuestaDeComprobacion - 3);
    return;
  }
  exigir(respuesta.size() <= kMaximoBytesRespuestaDeComprobacion);
  const auto firma = leer_respuesta_de_comprobacion(respuesta);
  exigir(firma && iguales(*firma, datos));
}

void probar_saludo(gsl::span<const std::uint8_t> datos) {
  if (datos.empty()) {
    return;
  }
  const ClaseDeSaludo clase = clase_de_saludo(datos[0]);
  exigir(clase <= ClaseDeSaludo::comprobacion);
  exigir((clase == ClaseDeSaludo::comprobacion) == (datos[0] == kSaludoComprobacion));
  if (datos[0] == 0x50 || datos[0] == 0x51) {
    exigir(clase == ClaseDeSaludo::invalido);
  }
}

}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t largo) {
  const gsl::span<const std::uint8_t> entrada(datos, largo);
  probar_ping(entrada);
  probar_comprobacion(entrada);
  probar_respuesta_armada(entrada);
  probar_saludo(entrada);
  return 0;
}
