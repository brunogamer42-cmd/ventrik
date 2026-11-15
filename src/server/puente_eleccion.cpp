#include "server/puente_partes.h"

#include "common/cifrado/inicio.h"

#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

namespace ventrik::servidor {

struct EleccionDeRelay::Resolucion {
  std::mutex candado;
  std::vector<red::Direccion> direcciones;
  bool listo = false;
};

EleccionDeRelay::~EleccionDeRelay() {
  cerrar();
}

void EleccionDeRelay::empezar(std::vector<protocolo::RelayConocido> relays, Instante ahora) {
  resolucion_.reset();
  if (relays.size() > protocolo::kMaximoRelays) {
    relays.resize(protocolo::kMaximoRelays);
  }
  relays_ = std::move(relays);
  actual_ = 0;
  fallos_ = 0;
  cuando_ = ahora;
}

std::optional<std::pair<std::vector<red::Direccion>, protocolo::RelayConocido>> EleccionDeRelay::siguiente(Instante ahora) {
  if (relays_.empty() || ahora < cuando_) {
    return std::nullopt;
  }
  const auto& relay = relays_[actual_];
  if (relay.camino.tipo != protocolo::TipoDeCamino::nombre) {
    return std::make_pair(std::vector<red::Direccion>{relay.camino.direccion}, relay);
  }
  if (!resolucion_) {
    resolucion_ = std::make_shared<Resolucion>();
    const std::string nombre = relay.camino.nombre;
    const std::uint16_t puerto = relay.camino.direccion.puerto;
    try {
      std::thread([resolucion = resolucion_, nombre, puerto] {
        auto direcciones = red::resolver(nombre, puerto);
        std::lock_guard<std::mutex> candado(resolucion->candado);
        resolucion->direcciones = std::move(direcciones);
        resolucion->listo = true;
      }).detach();
    } catch (const std::system_error&) {
      fallo(ahora);
      return std::nullopt;
    }
    return std::nullopt;
  }
  std::vector<red::Direccion> direcciones;
  {
    std::lock_guard<std::mutex> candado(resolucion_->candado);
    if (!resolucion_->listo) {
      return std::nullopt;
    }
    direcciones = std::move(resolucion_->direcciones);
  }
  resolucion_.reset();
  if (direcciones.size() > 16u) {
    direcciones.resize(16u);
  }
  if (direcciones.empty()) {
    fallo(ahora);
    return std::nullopt;
  }
  return std::make_pair(std::move(direcciones), relay);
}

void EleccionDeRelay::fallo(Instante ahora) {
  resolucion_.reset();
  if (relays_.empty()) {
    return;
  }
  actual_ = (actual_ + 1) % relays_.size();
  if (actual_ != 0) {
    cuando_ = ahora;
    return;
  }
  std::uint32_t azar = 0;
  cifrado::aleatorio(nullptr, reinterpret_cast<unsigned char*>(&azar), sizeof azar);
  if (fallos_ < 1000u) {
    ++fallos_;
  }
  cuando_ = ahora + espera_del_puente(fallos_, azar);
}

void EleccionDeRelay::anda() {
  fallos_ = 0;
}

void EleccionDeRelay::cerrar() {
  resolucion_.reset();
  relays_.clear();
  actual_ = 0;
}

}
