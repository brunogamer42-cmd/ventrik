#include "common/protocol/nodo_mensajes.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace ventrik::protocolo {
namespace {
template <typename T>
void cerrar(Lector& lector, T& mensaje) {
  if (!lector.terminado()) {
    lector.marcar_error();
    mensaje = T{};
  }
}
}
void escribir(Escritor& escritor, const NodoHola& m) {
  escritor.escribir_u16(m.protocolo_minimo);
  escritor.escribir_u16(m.protocolo_maximo);
  escritor.escribir_u64(m.ahora);
  escritor.escribir_u16(m.fichas);
  for (auto r : m.resumenes) escritor.escribir_u64(r);
}
void leer(Lector& lector, NodoHola& m) {
  m = NodoHola{};
  m.protocolo_minimo = lector.leer_u16();
  m.protocolo_maximo = lector.leer_u16();
  m.ahora = lector.leer_u64();
  m.fichas = lector.leer_u16();
  for (std::size_t i = 0; i < kCajonesDeNodo; ++i) m.resumenes[i] = lector.leer_u64();
  cerrar(lector, m);
}
void escribir(Escritor& escritor, const NodoCajones& m) {
  escritor.escribir_u16(m.protocolo);
  escritor.escribir_u64(m.ahora);
  escritor.escribir_u16(m.fichas);
  escritor.escribir_u64(m.mascara);
}
void leer(Lector& lector, NodoCajones& m) {
  m = NodoCajones{};
  m.protocolo = lector.leer_u16();
  m.ahora = lector.leer_u64();
  m.fichas = lector.leer_u16();
  m.mascara = lector.leer_u64();
  cerrar(lector, m);
}
void escribir(Escritor& escritor, const NodoIndice& m) {
  if (m.cajon >= kCajonesDeNodo || m.entradas.size() > kMaximoFichasPorCajon) {escritor.marcar_error();return;}
  cifrado::Huella::Bytes prev{}; bool tiene = false;
  for (const auto& e : m.entradas) {
    if ((e.huella[0] >> 2) != m.cajon || (tiene && !(prev < e.huella))) {escritor.marcar_error();return;}
    prev = e.huella; tiene = true;
  }
  escritor.escribir_u8(m.cajon);
  escritor.escribir_u16(static_cast<std::uint16_t>(m.entradas.size()));
  for (const auto& e : m.entradas) {
    escritor.escribir_bytes(e.huella);
    escritor.escribir_u64(e.fecha);
  }
}
void leer(Lector& lector, NodoIndice& m) {
  m = NodoIndice{};
  std::uint8_t caj = lector.leer_u8();
  if (caj >= kCajonesDeNodo) {lector.marcar_error();return;}
  std::uint16_t n = lector.leer_u16();
  if (n > kMaximoFichasPorCajon) {lector.marcar_error();return;}
  m.cajon = caj;
  m.entradas.reserve(n);
  cifrado::Huella::Bytes prev{};
  for (std::uint16_t i = 0; i < n; ++i) {
    auto sp = lector.leer_bytes(32);
    if (sp.size() < 32) {lector.marcar_error(); m = NodoIndice{}; return;}
    cifrado::Huella::Bytes h{};
    std::copy(sp.begin(), sp.end(), h.begin());
    if ((h[0] >> 2) != caj || (i > 0 && !(prev < h))) {lector.marcar_error(); m = NodoIndice{}; return;}
    m.entradas.push_back({h, lector.leer_u64()});
    prev = h;
  }
  cerrar(lector, m);
}
void escribir(Escritor& escritor, const NodoListo& mensaje) { (void)escritor; (void)mensaje; }
void leer(Lector& lector, NodoListo& m) { m = NodoListo{}; cerrar(lector, m); }
}
