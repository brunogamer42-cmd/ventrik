#pragma once

#include <cstddef>
#include <cstdint>
#include <set>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/huella.h"
#include "common/protocol/bytes.h"
#include "common/protocol/caminos.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_fichas.h"
#include "common/protocol/mensajes.h"
#include "common/protocol/pedidos.h"

namespace ventrik::protocolo {
struct DirectorioPedirLista {
  static constexpr TipoMensaje kTipo = TipoMensaje::directorio_pedir_lista;
  std::uint64_t version = 0;
  std::uint64_t prueba_de_trabajo = 0;
};

struct DirectorioParteDeLista {
  static constexpr TipoMensaje kTipo = TipoMensaje::directorio_parte_de_lista;
  std::uint64_t version = 0;
  std::uint16_t parte = 0;
  std::uint16_t total = 0;
  std::vector<FichaPublica> fichas;
};

struct DirectorioSinCambios {
  static constexpr TipoMensaje kTipo = TipoMensaje::directorio_sin_cambios;
  std::uint64_t version = 0;
};

#define VENTRIK_MENSAJE(Tipo)                             \
  void escribir(Escritor& escritor, const Tipo& mensaje); \
  void leer(Lector& lector, Tipo& mensaje);

VENTRIK_MENSAJE(DirectorioPedirLista)
VENTRIK_MENSAJE(DirectorioParteDeLista)
VENTRIK_MENSAJE(DirectorioSinCambios)

#undef VENTRIK_MENSAJE

std::vector<DirectorioParteDeLista> partir_lista(std::uint64_t version, const std::vector<FichaPublica>& fichas);

class ArmadoDeLista {
 public:
  explicit ArmadoDeLista(ReglasDeEnlace reglas);
  bool agregar(gsl::span<const std::uint8_t> cuerpo);
  bool completa() const;
  std::uint64_t version() const;
  std::vector<FichaPublica> soltar();

 private:
  ReglasDeEnlace reglas_;
  std::uint64_t version_ = 0;
  std::uint16_t total_ = 0;
  std::uint16_t siguiente_ = 0;
  std::size_t bytes_ = 0;
  bool roto_ = false;
  std::set<cifrado::Huella::Bytes> huellas_;
  std::vector<FichaPublica> fichas_;
};
}
