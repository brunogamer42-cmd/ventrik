#pragma once

#include <cstdint>
#include <optional>

#include "common/cifrado/huella.h"
#include "common/protocol/bytes.h"
#include "common/protocol/caminos.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_ficha.h"
#include "common/red/red.h"

namespace ventrik::protocolo {
struct RelayDeFicha {
  Camino camino;
  cifrado::Huella::Bytes huella{};
};

struct FichaAnotada {
  Ficha ficha;
  std::uint16_t puerto = 0;
  std::optional<RelayDeFicha> relay;
  std::uint16_t ms_al_relay = kSinMedir;
};

struct FichaPublica {
  cifrado::Huella::Bytes huella{};
  std::uint16_t version_de_protocolo = 0;
  Ficha ficha;
  std::optional<red::Direccion> directo;
  std::optional<RelayDeFicha> relay;
  std::uint16_t ms_al_relay = kSinMedir;
};

bool es_ficha_anotada_aceptable(const FichaAnotada& ficha, const ReglasDeEnlace& reglas);
bool es_ficha_publica_aceptable(const FichaPublica& ficha, const ReglasDeEnlace& reglas);
void escribir_ficha_anotada(Escritor& escritor, const FichaAnotada& ficha);
void leer_ficha_anotada(Lector& lector, FichaAnotada& ficha);
void escribir_ficha_publica(Escritor& escritor, const FichaPublica& ficha);
void leer_ficha_publica(Lector& lector, FichaPublica& ficha);
}
