#pragma once

#include <string>
#include <vector>

#include "common/protocol/bytes.h"
#include "common/protocol/caminos.h"
#include "common/protocol/directorio.h"

namespace ventrik::protocolo {
struct ConfigDeLista {
  bool aparecer = false;
  bool oficial = true;
  bool oficial_local = false;
  std::vector<RelayConocido> directorios;
  std::string descripcion;
  Categoria categoria = Categoria::charla;
  std::vector<std::string> etiquetas;
  std::string pais;
  std::string ciudad;
  std::string reglas;
};

bool es_config_de_lista_valida(const ConfigDeLista& config);
void escribir_config_de_lista(Escritor& escritor, const ConfigDeLista& config);
void leer_config_de_lista(Lector& lector, ConfigDeLista& config);
}
