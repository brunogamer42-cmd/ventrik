#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "common/cifrado/huella.h"
#include "common/cifrado/secreto.h"
#include "common/cifrado/sobre.h"
#include "common/protocol/caminos.h"
#include "common/protocol/relay.h"

namespace ventrik::protocolo {

constexpr cifrado::Argon2 kArgon2HuellaLenta{16 * 1024, 2};

using PruebaLenta = std::array<std::uint8_t, kBytesPruebaLenta>;

struct CodigoLento {
  std::array<std::uint8_t, kBytesHuellaLenta> busqueda{};
  PruebaLenta clave{};
  ~CodigoLento() { cifrado::borrar(clave); }
};

std::optional<CodigoLento> huella_lenta(const CodigoCorto& codigo);
std::optional<PruebaLenta> prueba_lenta(const PruebaLenta& clave, const cifrado::Huella::Bytes& huella_servidor);
bool prueba_lenta_valida(const CodigoLento& lento, const cifrado::Huella::Bytes& huella_servidor,
                         const PruebaLenta& prueba);

}
