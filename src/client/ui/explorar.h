#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "client/red_local.h"
#include "common/textos.h"

namespace ventrik::ui {

struct PantallaExplorar {
  Idioma idioma{};
  bool buscando = false;
  std::vector<cliente::Encontrado> encontrados;
  std::optional<cliente::Encontrado> por_confirmar;
};

struct PedidoExplorar {
  bool volver = false;
  bool buscar = false;
  bool buscar_por_puerto = false;
  std::optional<std::size_t> conectar;
  std::optional<cliente::Encontrado> confiar;
};

PedidoExplorar dibujar_explorar(PantallaExplorar& pantalla);

}

