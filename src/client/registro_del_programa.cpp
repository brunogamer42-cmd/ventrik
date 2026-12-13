#include "client/registro_del_programa.h"
#include "client/horas.h"
#include "common/protocol/bytes.h"
#include <algorithm>

namespace ventrik::cliente {

void RegistroDelPrograma::anotar(EventoDelPrograma evento, std::uint32_t a, std::uint32_t b) {
  std::lock_guard<std::mutex> lock(candado_);
  auto idx = proximo_.load(std::memory_order_relaxed);
  eventos_[idx] = {ahora_ms(), evento, a, b};
  proximo_.store((idx + 1) % kMaximoEventos, std::memory_order_release);
  auto actual = cuantos_.load(std::memory_order_relaxed);
  if (actual < kMaximoEventos) {
    cuantos_.store(actual + 1, std::memory_order_release);
  }
}

std::vector<EventoAnotado> RegistroDelPrograma::copia() const {
  std::lock_guard<std::mutex> lock(candado_);
  auto cuantos = cuantos_.load(std::memory_order_relaxed);
  if (cuantos == 0) return {};
  auto proximo = proximo_.load(std::memory_order_relaxed);
  std::size_t inicio = (proximo + kMaximoEventos - cuantos) % kMaximoEventos;
  std::vector<EventoAnotado> resultado;
  resultado.reserve(cuantos);
  for (std::size_t i = 0; i < cuantos; ++i) {
    resultado.push_back(eventos_[(inicio + i) % kMaximoEventos]);
  }
  return resultado;
}

std::size_t RegistroDelPrograma::volcar(gsl::span<std::uint8_t> destino) const noexcept {
  auto cuantos = cuantos_.load(std::memory_order_acquire);
  if (cuantos == 0) return 0;
  auto proximo = proximo_.load(std::memory_order_acquire);
  std::size_t max_events = destino.size() / kBytesPorEvento;
  std::size_t escribir = std::min(cuantos, max_events);
  if (escribir == 0) return 0;
  std::size_t inicio = (proximo + kMaximoEventos - cuantos) % kMaximoEventos;
  std::size_t offset = 0;
  for (std::size_t i = 0; i < escribir; ++i) {
    std::size_t idx = (inicio + i) % kMaximoEventos;
    const auto& e = eventos_[idx];
    for (int j = 0; j < 8; ++j) {
      destino[offset++] = static_cast<std::uint8_t>(e.ms >> (8 * j));
    }
    destino[offset++] = static_cast<std::uint8_t>(e.evento);
    for (int j = 0; j < 4; ++j) {
      destino[offset++] = static_cast<std::uint8_t>(e.a >> (8 * j));
    }
    for (int j = 0; j < 4; ++j) {
      destino[offset++] = static_cast<std::uint8_t>(e.b >> (8 * j));
    }
  }
  return escribir * kBytesPorEvento;
}

RegistroDelPrograma& registro_del_programa() {
  static RegistroDelPrograma instancia;
  return instancia;
}

std::vector<std::uint8_t> armar_eventos(const std::vector<EventoAnotado>& eventos) {
  if (eventos.size() > kMaximoEventos) return {};
  ventrik::protocolo::Escritor escritor;
  for (const auto& e : eventos) {
    escritor.escribir_u64(e.ms);
    escritor.escribir_u8(static_cast<std::uint8_t>(e.evento));
    escritor.escribir_u32(e.a);
    escritor.escribir_u32(e.b);
  }
  return std::move(escritor).soltar();
}

std::optional<std::vector<EventoAnotado>> leer_eventos(gsl::span<const std::uint8_t> datos, std::size_t cantidad) {
  if (cantidad > kMaximoEventos) return std::nullopt;
  if (datos.size() != cantidad * kBytesPorEvento) return std::nullopt;
  ventrik::protocolo::Lector lector(datos);
  std::vector<EventoAnotado> resultado;
  resultado.reserve(cantidad);
  for (std::size_t i = 0; i < cantidad; ++i) {
    std::uint64_t ms = lector.leer_u64();
    std::uint8_t evento_byte = lector.leer_u8();
    std::uint32_t a = lector.leer_u32();
    std::uint32_t b = lector.leer_u32();
    if (!lector.ok() || evento_byte < 1 || evento_byte > 6) {
      return std::nullopt;
    }
    resultado.push_back({ms, static_cast<EventoDelPrograma>(evento_byte), a, b});
  }
  if (!lector.terminado()) return std::nullopt;
  return resultado;
}

}
