#pragma once

#include <cstdint>
#include <string>

#include "common/cifrado/huella.h"
#include "common/protocol/caminos.h"
#include "common/red/red.h"
#include "server/proteccion.h"

namespace ventrik::servidor {

struct DatosParaRedLocal {
  cifrado::Huella::Bytes huella{};
  std::uint16_t puerto = 0;
  std::uint16_t personas = 0;
  std::uint16_t tope = 0;
  bool con_contrasena = false;
  bool solo_con_invitacion = false;
  std::string nombre;
};

class AnuncioEnRedLocal {
 public:
  bool abrir(const protocolo::ConfigDeRed&) { return false; }
  const red::Socket* socket() const { return nullptr; }
  void atender(const DatosParaRedLocal&, Instante) {}
  void cerrar() {}
};

}
