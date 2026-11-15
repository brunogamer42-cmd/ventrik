#include "server/puente_relay.h"

#include <algorithm>
#include <utility>

#include "common/cifrado/secreto.h"

namespace ventrik::servidor {

bool PuenteRelay::iniciar(const protocolo::ConfigDeRed& config, const cifrado::IdentidadServidor& identidad,
                          EnviarUdp enviar, Instante ahora) {
  cerrar();
  ultimo_udp_ = {};
  if (!config.usar_relay || config.relays.empty()) {
    return false;
  }
  identidad_ = &identidad;
  enviar_ = std::move(enviar);
  if (!config_) {
    config_ = cifrado::ConfigTls::para_programa();
  }
  if (!config_) {
    return false;
  }
  eleccion_.empezar(config.relays, ahora);
  prendido_ = true;
  estado_ = protocolo::EstadoRelay::conectando;
  return true;
}

std::vector<const red::Socket*> PuenteRelay::para_leer() const {
  std::vector<const red::Socket*> sockets;
  if (consulta_ && consulta_->fase() != ConsultaAlRelay::Fase::conectando && consulta_->socket() != nullptr) {
    sockets.push_back(consulta_->socket());
  }
  return sockets;
}

std::vector<const red::Socket*> PuenteRelay::para_escribir() const {
  auto sockets = datos_.sockets();
  if (consulta_ && consulta_->quiere_escribir() && consulta_->socket() != nullptr) {
    sockets.push_back(consulta_->socket());
  }
  return sockets;
}

Instante PuenteRelay::espera(Instante ahora) const {
  if (!prendido_) {
    return ahora + std::chrono::hours(1);
  }
  if (!consulta_) {
    return std::max(eleccion_.cuando(), ahora + std::chrono::milliseconds(50));
  }
  auto cuando = consulta_->espera(ahora);
  if (consulta_->fase() == ConsultaAlRelay::Fase::conectando || datos_.a_medio_abrir() > 0) {
    cuando = std::min(cuando, ahora + std::chrono::milliseconds(250));
  }
  if (anotada_ && consulta_->testigo()) {
    if (ultimo_udp_ == Instante{}) {
      cuando = ahora;
    } else if (!numeros_por_relay_.empty()) {
      cuando = std::min(cuando, ultimo_udp_ + kAvisoDelPuente);
    }
  }
  return cuando;
}

void PuenteRelay::atender(Instante ahora, const PuedeEntrar& puede_entrar) {
  if (!prendido_) {
    return;
  }
  atender_consulta(ahora, puede_entrar);
  datos_.atender(ahora);
  auto fallidas = datos_.tomar_fallidas();
  for (auto& pase : fallidas) {
    entregadas_.erase(pase);
    cifrado::borrar(pase);
  }
  mandar_aviso(ahora);
}

void PuenteRelay::atender_consulta(Instante ahora, const PuedeEntrar& puede_entrar) {
  if (!consulta_) {
    auto elegido = eleccion_.siguiente(ahora);
    if (!elegido) {
      return;
    }
    consulta_ = std::make_unique<ConsultaAlRelay>(elegido->second, std::move(elegido->first), *config_, *identidad_,
                                                  ahora);
    estado_ = protocolo::EstadoRelay::conectando;
  }
  consulta_->atender(ahora);
  if (consulta_->fase() == ConsultaAlRelay::Fase::caida) {
    caida(ahora);
    return;
  }
  if (consulta_->fase() != ConsultaAlRelay::Fase::anotada) {
    return;
  }
  if (!anotada_) {
    anotada_ = true;
    estado_ = protocolo::EstadoRelay::anotado;
    eleccion_.anda();
    destinos_ = consulta_->en_uso();
    pedir_codigos_ = true;
    ultimo_udp_ = {};
  }
  recibir_personas(ahora, puede_entrar);
}

std::vector<NuevaPorRelay> PuenteRelay::tomar_nuevas() {
  return datos_.tomar();
}

}
