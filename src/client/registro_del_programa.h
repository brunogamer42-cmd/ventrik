#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include <gsl/gsl>

#include "common/textos.h"

namespace ventrik::cliente {

enum class EventoDelPrograma : std::uint8_t {
  arranco = 1,
  cierre_anterior = 2,
  reporte_guardado = 3,
  reporte_enviado = 4,
  reporte_sin_buzon = 5,
  reporte_negado = 6
};

struct EventoAnotado {
  std::uint64_t ms = 0;
  EventoDelPrograma evento = EventoDelPrograma::arranco;
  std::uint32_t a = 0;
  std::uint32_t b = 0;
};

constexpr std::size_t kMaximoEventos = 200;
constexpr std::size_t kBytesPorEvento = 17;

class RegistroDelPrograma {
 public:
  void anotar(EventoDelPrograma evento, std::uint32_t a = 0, std::uint32_t b = 0);
  std::vector<EventoAnotado> copia() const;
  std::size_t volcar(gsl::span<std::uint8_t> destino) const noexcept;

 private:
  mutable std::mutex candado_;
  std::array<EventoAnotado, kMaximoEventos> eventos_{};
  std::atomic<std::size_t> cuantos_{0};
  std::atomic<std::size_t> proximo_{0};
};

RegistroDelPrograma& registro_del_programa();
std::vector<std::uint8_t> armar_eventos(const std::vector<EventoAnotado>& eventos);
std::optional<std::vector<EventoAnotado>> leer_eventos(gsl::span<const std::uint8_t> datos, std::size_t cantidad);
std::string linea_de_evento(const EventoAnotado& evento, Idioma idioma);

}
