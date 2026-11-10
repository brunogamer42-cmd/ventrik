#pragma once

#include "common/textos.h"

namespace ventrik::ui {

struct PantallaExplorar {
  Idioma idioma{};
};

struct PedidoExplorar {
  bool volver = false;
};

PedidoExplorar dibujar_explorar(PantallaExplorar& pantalla);

}
