#pragma once

#include <chrono>

#include "common/cifrado/huella.h"
#include "common/protocol/caminos.h"
#include "common/red/red.h"

namespace ventrik::cliente {

enum class Busqueda { encontrado, no_esta, sin_relay };

struct CodigoEncontrado {
  Busqueda busqueda = Busqueda::sin_relay;
  cifrado::Huella::Bytes huella_servidor{};
};

CodigoEncontrado buscar_codigo(const protocolo::RelayConocido& relay, const protocolo::CodigoCorto& codigo,
                               std::chrono::milliseconds plazo, const red::Socket* cancelar);

}
