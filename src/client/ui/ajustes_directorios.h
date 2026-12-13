#pragma once

#include <functional>
#include <optional>
#include <string>

#include "client/guardados.h"
#include "client/ui/piezas.h"
#include "common/protocol/caminos.h"
#include "common/textos.h"

namespace ventrik::ui {

struct EstadoDeDirectorios {
  Campo enlace{};
  std::optional<protocolo::RelayConocido> por_confirmar;
  std::string error;
  std::optional<protocolo::RelayConocido> oficial;
  bool oficial_leido = false;
};

void reiniciar_directorios(EstadoDeDirectorios& estado);

float dibujar_directorios_de_ajustes(Idioma idioma, EstadoDeDirectorios& estado, const cliente::Guardados& actuales,
                                     const std::function<cliente::Guardados&()>& cambiar, float x, float y,
                                     float ancho);

float dibujar_agregar_directorio(Idioma idioma, EstadoDeDirectorios& estado, const cliente::Guardados& actuales,
                                 const std::function<cliente::Guardados&()>& cambiar, float x, float y, float ancho);

}
