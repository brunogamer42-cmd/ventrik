#pragma once

#include <vector>

#include "common/protocol/caminos.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "server/proteccion.h"

namespace ventrik::servidor {

class PuenteRelay {
 public:
  bool iniciar(const protocolo::ConfigDeRed&) { return false; }
  std::vector<const red::Socket*> sockets() const { return {}; }
  void atender(Instante) {}
  void atender_udp(const protocolo::ControlUdp&, const red::Direccion&, Instante) {}
  protocolo::EstadoRelay estado() const { return protocolo::EstadoRelay::apagado; }
  void cerrar() {}
};

}
