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

inline bool oficial_prendido(const Guardados& guardados) {
  return ajuste_o(guardados, Ajuste::directorio_oficial, kDirectorioOficialDeFabrica) != 0;
}

inline std::vector<protocolo::RelayConocido> directorios_activos(
    const Guardados& guardados, const std::optional<protocolo::RelayConocido>& oficial) {
  std::vector<protocolo::RelayConocido> activos;
  if (oficial && oficial_prendido(guardados)) {
    activos.push_back(*oficial);
  }
  activos.insert(activos.end(), guardados.directorios.begin(), guardados.directorios.end());
  return activos;
}

inline DestinoDePrueba destino_de_prueba(const std::vector<protocolo::RelayConocido>& relays,
                                         const Guardados& guardados,
                                         const std::optional<protocolo::RelayConocido>& oficial) {
  DestinoDePrueba resultado;
  if (!relays.empty()) {
    resultado.destino = relays.front();
    return resultado;
  }
  const auto activos = directorios_activos(guardados, oficial);
  if (!activos.empty()) {
    resultado.destino = activos.front();
    resultado.por_directorio = true;
  }
  return resultado;
}

}
