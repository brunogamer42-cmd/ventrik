#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "client/comprimidos.h"
#include "client/ui/piezas.h"
#include "common/cifrado/secreto.h"
#include "common/textos.h"

namespace ventrik::ui {
enum class EstadoProtegido : std::uint8_t { escribiendo, bajando_base, abriendo, analizando };

struct DialogoProtegido {
  bool abierto = false;
  bool abrir = false;
  std::string nombre;
  std::uint64_t tamano = 0;
  std::string canal;
  bool servidor_rechaza = false;
  bool falta_base = false;
  EstadoProtegido estado = EstadoProtegido::escribiendo;
  std::string error;
  bool enfocar = false;
  Campo contrasena{};
  std::function<void(cifrado::Secreto)> al_analizar;
  std::function<void()> al_cancelar;
};

std::string texto_de_tamano(Idioma idioma, std::uint64_t bytes);

void abrir_protegido(DialogoProtegido& dialogo, std::string nombre, std::uint64_t tamano, std::string canal,
                     bool servidor_rechaza, bool falta_base);

void avance_protegido(DialogoProtegido& dialogo, cliente::Etapa etapa);

void fin_protegido(Idioma idioma, DialogoProtegido& dialogo, cliente::Motivo motivo);

void dibujar_protegido(Idioma idioma, DialogoProtegido& dialogo);

}
