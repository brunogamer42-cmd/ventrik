#include "server/puente_consulta.h"

#include <algorithm>
#include <utility>

namespace ventrik::servidor {
namespace {
constexpr std::chrono::seconds kPlazoParaAnotarse{30};
constexpr std::size_t kMaximoDestinos = 16;
}

ConsultaAlRelay::ConsultaAlRelay(const protocolo::RelayConocido& relay,
                                 std::vector<red::Direccion> destinos,
                                 const cifrado::ConfigTls& config,
                                 const cifrado::IdentidadServidor& identidad,
                                 Instante ahora)
    : relay_(relay),
      destinos_(std::move(destinos)),
      config_(config),
      identidad_(identidad) {
  if (destinos_.size() > kMaximoDestinos) {
    destinos_.resize(kMaximoDestinos);
  }
  limite_ = ahora + kPlazoParaAnotarse;
  conectar_siguiente(ahora);
}

void ConsultaAlRelay::conectar_siguiente(Instante ahora) {
  while (destino_ < destinos_.size()) {
    conectando_ = red::empezar_a_conectar(destinos_[destino_]);
    if (conectando_.valido()) {
      intento_ = ahora;
      return;
    }
    ++destino_;
  }
  caer();
}

void ConsultaAlRelay::caer() {
  fase_ = Fase::caida;
  consulta_.reset();
  conectando_ = red::Socket{};
  desafio_.reset();
  personas_.clear();
}

const red::Socket* ConsultaAlRelay::socket() const {
  if (consulta_) {
    return &consulta_->socket();
  }
  if (conectando_.valido()) {
    return &conectando_;
  }
  return nullptr;
}

bool ConsultaAlRelay::quiere_escribir() const {
  if (fase_ == Fase::conectando) {
    return conectando_.valido();
  }
  if (consulta_) {
    return consulta_->quiere_escribir() || !consulta_->por_enviar().empty();
  }
  return false;
}

Instante ConsultaAlRelay::espera(Instante ahora) const {
  if (fase_ == Fase::caida || fase_ == Fase::trabajando ||
      (consulta_ && consulta_->datos_guardados())) {
    return ahora;
  }
  if (fase_ == Fase::anotada) {
    return ping_mandado_ + kPingDelPuente;
  }
  if (fase_ == Fase::conectando) {
    return std::min(limite_, intento_ + kPlazoDelPuente);
  }
  return limite_;
}

void ConsultaAlRelay::atender(Instante ahora) {
  if (fase_ == Fase::caida) {
    return;
  }
  if (fase_ != Fase::anotada && ahora >= limite_) {
    caer();
    return;
  }
  if (fase_ == Fase::conectando) {
    switch (red::revisar_conexion(conectando_)) {
      case red::Conectando::esperar:
        if (ahora >= intento_ + kPlazoDelPuente) {
          ++destino_;
          conectar_siguiente(ahora);
        }
        return;
      case red::Conectando::fallo:
        ++destino_;
        conectar_siguiente(ahora);
        return;
      case red::Conectando::listo:
        consulta_ = std::make_unique<relay::ConexionDeConsulta>(
            std::move(conectando_), destinos_[destino_], config_, limite_);
        if (!consulta_->exigir_huella(cifrado::Huella(relay_.huella))) {
          caer();
          return;
        }
        fase_ = Fase::cifrando;
        break;
    }
  }
  if (fase_ == Fase::anotada) {
    if (ahora - ping_mandado_ >= kPingDelPuente) {
      protocolo::Ping ping;
      ping.marca = ++marca_ping_;
      consulta_->mandar(ping);
      ping_mandado_ = ahora;
    }
  }
  trabajar(ahora);
  if (fase_ == Fase::caida) {
    return;
  }
  for (int vuelta = 0; vuelta < 4; ++vuelta) {
    avanzar(ahora);
    if (fase_ == Fase::caida) {
      break;
    }
    if (consulta_->por_enviar().empty() && !consulta_->datos_guardados()) {
      break;
    }
  }
}

std::vector<protocolo::RelayPersonaNueva> ConsultaAlRelay::tomar_personas() {
  return std::exchange(personas_, {});
}

}
