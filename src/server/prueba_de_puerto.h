#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "common/protocol/caminos.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "server/proteccion.h"

namespace ventrik::servidor {

class PruebaDePuerto {
 public:
  void esperar(const protocolo::NumeroDePrueba&, const std::vector<red::Direccion>&, Instante) {}
  std::optional<std::array<std::uint8_t, protocolo::kBytesSaludoBinario>> atender_tcp(const protocolo::SaludoBinario&,
                                                                                      const red::Direccion&, Instante) {
    return std::nullopt;
  }
  std::optional<std::vector<std::uint8_t>> atender_udp(const protocolo::ControlUdp&, const red::Direccion&, Instante) {
    return std::nullopt;
  }
  void revisar(Instante) {}
};

}
