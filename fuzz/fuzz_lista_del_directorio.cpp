#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include <gsl/gsl>

#include "client/lista_del_directorio.h"
#include "common/protocol/marcos.h"

using namespace ventrik;
using namespace ventrik::cliente;

namespace {

void exigir(bool condicion) {
  if (!condicion) {
    std::abort();
  }
}

class Cursor {
 public:
  explicit Cursor(gsl::span<const std::uint8_t> datos) : datos_(datos) {}
  std::uint8_t u8() { return pos_ < datos_.size() ? datos_[pos_++] : std::uint8_t{0}; }
  std::uint16_t u16() {
    const auto bajo = u8();
    return static_cast<std::uint16_t>(bajo | (u8() << 8));
  }
  std::vector<std::uint8_t> tomar(std::size_t cuantos) {
    cuantos = std::min(cuantos, datos_.size() - pos_);
    std::vector<std::uint8_t> salida(datos_.begin() + static_cast<std::ptrdiff_t>(pos_),
                                     datos_.begin() + static_cast<std::ptrdiff_t>(pos_ + cuantos));
    pos_ += cuantos;
    return salida;
  }
  bool quedan() const { return pos_ < datos_.size(); }

 private:
  gsl::span<const std::uint8_t> datos_;
  std::size_t pos_ = 0;
};

}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t tamano) {
  if (tamano == 0) {
    return 0;
  }
  Cursor cursor(gsl::span<const std::uint8_t>(datos, tamano));
  const std::size_t marcos = cursor.u8() % 16 + 1;
  VueltaDeLista vuelta;
  for (std::size_t i = 0; i < marcos && cursor.quedan(); ++i) {
    protocolo::Marco marco;
    marco.tipo = cursor.u16();
    marco.cuerpo = cursor.tomar(cursor.u16() % 2048);
    const auto paso = atender_marco(vuelta, marco);
    if (paso == PasoDeLista::terminar) {
      exigir(vuelta.fin.has_value());
      if (vuelta.fin->resultado == ResultadoDeLista::nueva) {
        exigir(vuelta.desafio.has_value());
      }
      break;
    }
    exigir(!vuelta.fin.has_value());
    if (paso == PasoDeLista::pedir) {
      exigir(vuelta.desafio.has_value() && vuelta.desafio->dificultad <= protocolo::kMaximaDificultadAceptada);
    }
  }
  return 0;
}
