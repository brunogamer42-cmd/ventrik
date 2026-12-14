#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "common/cifrado/huella.h"
#include "common/protocol/bytes.h"
#include "common/red/red.h"

namespace ventrik::protocolo {

constexpr std::size_t kNodosPorCubeta = 8;
constexpr std::size_t kEsperaPorCubeta = 2;
constexpr std::size_t kNodosDeUnaRedPorCubeta = 2;
constexpr std::size_t kNodosDeUnaRedEnLibreta = 8;
constexpr std::size_t kMaximoNodosEnLibreta = 256;
constexpr std::size_t kMaximoNodosEnEspera = 64;
constexpr std::uint8_t kFallosParaSacarNodo = 3;
constexpr std::size_t kCubetaPropia = 256;

struct Nodo {
  cifrado::Huella::Bytes id{};
  red::Direccion direccion;
  std::uint64_t visto = 0;
  std::uint8_t fallos = 0;
};

struct LibretaDeNodos {
  cifrado::Huella::Bytes propia{};
  std::vector<Nodo> activos;
  std::vector<Nodo> espera;
};

enum class Anotado : std::uint8_t { agregado, actualizado, en_espera, rechazado };

std::size_t cubeta_de(const cifrado::Huella::Bytes& propia, const cifrado::Huella::Bytes& id);
red::ClaveDeIp red_del_nodo(const red::Direccion& direccion);
Anotado anotar_nodo(LibretaDeNodos& libreta, const cifrado::Huella::Bytes& id, const red::Direccion& direccion,
                    std::uint64_t ahora);
void anotar_fallo(LibretaDeNodos& libreta, const cifrado::Huella::Bytes& id);
std::vector<Nodo> nodos_mas_cercanos(const LibretaDeNodos& libreta, const cifrado::Huella::Bytes& id,
                                     std::size_t cuantos);
void escribir_libreta(Escritor& escritor, const LibretaDeNodos& libreta);
void leer_libreta(Lector& lector, LibretaDeNodos& libreta);

}
