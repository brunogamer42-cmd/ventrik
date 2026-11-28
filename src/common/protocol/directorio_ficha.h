#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "common/niveles.h"
#include "common/protocol/bytes.h"
#include "common/protocol/directorio.h"

namespace ventrik::protocolo {
struct CanalDeFicha {
  std::string nombre;
  std::uint16_t personas = 0;
};

struct Ficha {
  std::string nombre;
  std::string descripcion;
  Categoria categoria = Categoria::charla;
  std::vector<std::string> etiquetas;
  std::string pais;
  std::string ciudad;
  std::uint16_t personas = 0;
  std::uint16_t tope = 0;
  bool con_contrasena = false;
  bool solo_con_invitacion = false;
  Nivel nivel = Nivel::basico;
  std::vector<CanalDeFicha> canales;
  std::string reglas;
};

bool es_ficha_valida(const Ficha& ficha);
void escribir_ficha(Escritor& escritor, const Ficha& ficha);
void leer_ficha(Lector& lector, Ficha& ficha);

void escribir_pais(Escritor& escritor, const std::string& pais);
void leer_pais(Lector& lector, std::string& pais);
void escribir_etiquetas(Escritor& escritor, const std::vector<std::string>& etiquetas);
void leer_etiquetas(Lector& lector, std::vector<std::string>& etiquetas);
}
