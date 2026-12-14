#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "common/cifrado/clave.h"
#include "common/protocol/bytes.h"
#include "common/protocol/directorio_fichas.h"

namespace ventrik::protocolo {

constexpr char kEtiquetaFichaFirmada[] = "ventrik ficha v1";
constexpr std::uint64_t kSegundosDeVidaDeFicha = 1800;
constexpr std::uint64_t kMargenDeRelojDeFicha = 7200;
constexpr std::size_t kMinimoFirmaDeFicha = 8;

struct FichaFirmada {
  cifrado::ClavePublica clave{};
  std::uint64_t fecha = 0;
  FichaPublica publica;
  std::vector<std::uint8_t> firma;
};

std::vector<std::uint8_t> lo_que_firma_la_ficha(const FichaFirmada& ficha);
std::optional<FichaFirmada> firmar_ficha(const FichaPublica& publica, const cifrado::Clave& clave, std::uint64_t fecha);
bool es_ficha_firmada_valida(const FichaFirmada& ficha, std::uint64_t ahora);
void escribir_ficha_firmada(Escritor& escritor, const FichaFirmada& ficha);
void leer_ficha_firmada(Lector& lector, FichaFirmada& ficha);

}
