#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "common/cifrado/huella.h"
#include "common/protocol/bytes.h"
#include "common/protocol/ficha_firmada.h"

namespace ventrik::protocolo {

constexpr std::size_t kCajonesDeNodo = 64;
constexpr std::size_t kMaximoFichasPorCajon = 128;
constexpr std::size_t kMaximoFichasPorPedido = 8;
constexpr std::size_t kMaximoCuerpoNodo = 40960;
constexpr std::uint16_t kProtocoloDeNodo = 1;

struct NodoHola {
  std::uint16_t protocolo_minimo = kProtocoloDeNodo;
  std::uint16_t protocolo_maximo = kProtocoloDeNodo;
  std::uint64_t ahora = 0;
  std::uint16_t fichas = 0;
  std::array<std::uint64_t, kCajonesDeNodo> resumenes{};
};

struct NodoCajones {
  std::uint16_t protocolo = kProtocoloDeNodo;
  std::uint64_t ahora = 0;
  std::uint16_t fichas = 0;
  std::uint64_t mascara = 0;
};

struct EntradaDeIndiceDeNodo {
  cifrado::Huella::Bytes huella{};
  std::uint64_t fecha = 0;
};

struct NodoIndice {
  std::uint8_t cajon = 0;
  std::vector<EntradaDeIndiceDeNodo> entradas;
};

struct NodoPedirFichas {
  std::vector<cifrado::Huella::Bytes> huellas;
};

struct NodoFichas {
  std::vector<FichaFirmada> fichas;
};

struct NodoListo {};

void escribir(Escritor& escritor, const NodoHola& mensaje);
void leer(Lector& lector, NodoHola& mensaje);
void escribir(Escritor& escritor, const NodoCajones& mensaje);
void leer(Lector& lector, NodoCajones& mensaje);
void escribir(Escritor& escritor, const NodoIndice& mensaje);
void leer(Lector& lector, NodoIndice& mensaje);
void escribir(Escritor& escritor, const NodoPedirFichas& mensaje);
void leer(Lector& lector, NodoPedirFichas& mensaje);
void escribir(Escritor& escritor, const NodoFichas& mensaje);
void leer(Lector& lector, NodoFichas& mensaje);
void escribir(Escritor& escritor, const NodoListo& mensaje);
void leer(Lector& lector, NodoListo& mensaje);

}
