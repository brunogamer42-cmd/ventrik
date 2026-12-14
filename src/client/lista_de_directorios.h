#pragma once

#include <algorithm>
#include <optional>
#include <vector>

#include "client/guardados.h"
#include "common/protocol/caminos.h"
#include "common/protocol/directorio.h"

namespace ventrik::cliente {

enum class AgregarDirectorio { agregado, repetido, lleno };

struct DestinoDePrueba {
  std::optional<protocolo::RelayConocido> destino;
  bool por_directorio = false;
};

inline AgregarDirectorio agregar_directorio(Guardados& guardados, const protocolo::RelayConocido& directorio) {
  const auto repetido = std::find_if(guardados.directorios.begin(), guardados.directorios.end(),
                                     [&directorio](const protocolo::RelayConocido& existente) {
                                       return existente.huella == directorio.huella;
                                     });
  if (repetido != guardados.directorios.end()) {
    return AgregarDirectorio::repetido;
  }
  if (guardados.directorios.size() >= protocolo::kMaximoDirectoriosAgregados) {
    return AgregarDirectorio::lleno;
  }
  guardados.directorios.push_back(directorio);
  return AgregarDirectorio::agregado;
}

inline bool quitar_directorio(Guardados& guardados, const cifrado::Huella::Bytes& huella) {
  const auto lugar = std::find_if(guardados.directorios.begin(), guardados.directorios.end(),
                                  [&huella](const protocolo::RelayConocido& directorio) {
                                    return directorio.huella == huella;
                                  });
  if (lugar == guardados.directorios.end()) {
    return false;
  }
  guardados.directorios.erase(lugar);
  return true;
}

inline DestinoDePrueba destino_de_prueba(const std::vector<protocolo::RelayConocido>& relays,
                                         const Guardados& guardados) {
  DestinoDePrueba resultado;
  if (!relays.empty()) {
    resultado.destino = relays.front();
    return resultado;
  }
  if (!guardados.directorios.empty()) {
    resultado.destino = guardados.directorios.front();
    resultado.por_directorio = true;
  }
  return resultado;
}

}
