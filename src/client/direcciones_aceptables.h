#pragma once

#include <algorithm>
#include <vector>

#include "client/invitacion.h"

namespace ventrik::cliente {

inline std::vector<red::Direccion> solo_aceptables(std::vector<red::Direccion> direcciones) {
  const auto reglas = reglas_de_esta_pc();
  direcciones.erase(
      std::remove_if(direcciones.begin(), direcciones.end(),
                     [&reglas](const red::Direccion& d) {
                       return !protocolo::es_direccion_aceptable(d, reglas);
                     }),
      direcciones.end());
  return direcciones;
}

}
