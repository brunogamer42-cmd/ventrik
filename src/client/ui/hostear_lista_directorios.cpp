#include "client/ui/hostear.h"

#include "client/guardados.h"
#include "client/invitacion.h"
#include "common/protocol/directorio_config.h"
#include "common/protocol/lista_del_servidor.h"

#include <algorithm>
#include <string_view>
#include <variant>

namespace ventrik::ui {
namespace protocolo = ventrik::protocolo;

std::optional<protocolo::RelayConocido> directorio_de_enlace(std::string_view texto) {
  const auto enlace = protocolo::leer_enlace(texto, cliente::reglas_de_esta_pc());
  if (!enlace) {
    return std::nullopt;
  }

  const auto* de_directorio = std::get_if<protocolo::EnlaceDeDirectorio>(&*enlace);
  if (de_directorio == nullptr) {
    return std::nullopt;
  }

  protocolo::RelayConocido relay;
  relay.camino = de_directorio->camino;
  relay.huella = de_directorio->huella;
  if (de_directorio->camino.tipo == protocolo::TipoDeCamino::nombre &&
      de_directorio->camino.nombre.size() <= protocolo::kMaximoBytesNombreRelay) {
    relay.nombre = de_directorio->camino.nombre;
  }

  if (!cliente::es_relay_valido(relay)) {
    return std::nullopt;
  }
  return relay;
}

std::optional<Clave> problema_de_agregar(const ListaDelPaso& lista, const protocolo::RelayConocido& nuevo) {
  const auto oficial = protocolo::directorio_oficial();
  if (oficial && oficial->huella == nuevo.huella) {
    return Clave::hostear_publica_repetido;
  }

  const auto repetido = std::any_of(lista.config.directorios.begin(), lista.config.directorios.end(),
                                    [&nuevo](const protocolo::RelayConocido& directorio) {
                                      return directorio.huella == nuevo.huella;
                                    });
  if (repetido) {
    return Clave::hostear_publica_repetido;
  }

  if (lista.config.directorios.size() >= protocolo::kMaximoDirectoriosAgregados) {
    return Clave::hostear_publica_lleno;
  }

  auto copia = lista.config;
  copia.directorios.push_back(nuevo);
  if (!protocolo::es_config_de_lista_valida(copia)) {
    return Clave::hostear_publica_enlace_roto;
  }

  return std::nullopt;
}

}
