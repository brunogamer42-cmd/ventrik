#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include <gsl/gsl>

#include "common/protocol/relay.h"
#include "common/red/red.h"

namespace ventrik::relay {

enum class Lectura { datos, esperar, cerrado };

struct Leido {
  Lectura estado = Lectura::esperar;
  std::size_t largo = 0;
};

Leido recibir_tcp(const red::Socket& cual, gsl::span<std::uint8_t> destino);
std::optional<std::size_t> enviar_tcp(const red::Socket& cual, gsl::span<const std::uint8_t> datos);
std::optional<std::uint8_t> mirar_primer_byte(const red::Socket& cual, bool& cerrado);

class JuntaDeSaludo {
 public:
  enum class Estado { falta, listo, malo };
  JuntaDeSaludo() = default;
  JuntaDeSaludo(const JuntaDeSaludo&) = delete;
  JuntaDeSaludo& operator=(const JuntaDeSaludo&) = delete;
  ~JuntaDeSaludo();
  Estado juntar(const red::Socket& cual);
  std::optional<protocolo::SaludoBinario> saludo() const;

 private:
  std::array<std::uint8_t, protocolo::kBytesSaludoBinario> bytes_{};
  std::size_t juntados_ = 0;
};

}
