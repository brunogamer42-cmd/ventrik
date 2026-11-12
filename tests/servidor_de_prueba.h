#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "common/cifrado/identidad.h"
#include "common/cifrado/inicio.h"
#include "server/servidor.h"
#include <doctest/doctest.h>

namespace prueba {

using namespace std::chrono_literals;

constexpr std::uint32_t kLocal = 0x7F000001;

inline ventrik::red::Direccion local_ipv6(std::uint16_t puerto) {
  ventrik::red::Direccion direccion;
  direccion.familia = ventrik::red::Familia::ipv6;
  direccion.ipv6[15] = 1;
  direccion.puerto = puerto;
  return direccion;
}

inline ventrik::cifrado::IdentidadServidor identidad_nueva() {
  auto identidad = ventrik::cifrado::IdentidadServidor::crear_nueva();
  REQUIRE(identidad);
  return std::move(*identidad);
}

inline const ventrik::cifrado::Secreto& clave_de_segundo_paso() {
  static const ventrik::cifrado::Secreto clave = [] {
    ventrik::cifrado::Secreto nueva(ventrik::cifrado::kBytesClaveSimetrica);
    REQUIRE(ventrik::cifrado::aleatorio(nullptr, nueva.bytes().data(), nueva.size()) == 0);
    return nueva;
  }();
  return clave;
}

inline bool esperar_que(const std::function<bool()>& condicion,
                        std::chrono::milliseconds limite = 5s) {
  const auto hasta = std::chrono::steady_clock::now() + limite;
  while (!condicion()) {
    if (std::chrono::steady_clock::now() >= hasta) {
      return false;
    }
    std::this_thread::sleep_for(10ms);
  }
  return true;
}

class ServidorDePrueba {
 public:
  using Evento = ventrik::servidor::Evento;

  explicit ServidorDePrueba(ventrik::servidor::Opciones opciones = {}) : ServidorDePrueba(std::move(opciones), nullptr) {}
  ServidorDePrueba(ventrik::servidor::Opciones opciones, ventrik::cifrado::IdentidadServidor* externa,
                   ventrik::red::Direccion escuchar = {kLocal, 0})
      : propia_(externa != nullptr ? std::nullopt : std::optional<ventrik::cifrado::IdentidadServidor>(identidad_nueva())),
        identidad_(externa != nullptr ? *externa : *propia_),
        escuchar_(escuchar) {
    opciones.escuchar = escuchar_;
    opciones.nombre_general = "General";
    servidor_ = std::make_unique<ventrik::servidor::Servidor>(
        identidad_, opciones,
        [this](Evento evento, const ventrik::red::Direccion&, const std::string& detalle) {
          {
            const std::lock_guard<std::mutex> candado(candado_);
            detalles_[static_cast<std::size_t>(evento)] = detalle;
          }
          ++eventos_[static_cast<std::size_t>(evento)];
        });
    ventrik::cifrado::Secreto clave(ventrik::cifrado::kBytesClaveSimetrica);
    REQUIRE(ventrik::cifrado::aleatorio(nullptr, clave.bytes().data(), clave.size()) == 0);
    servidor_->clave_del_historial(std::move(clave));
    servidor_->clave_del_segundo_paso(ventrik::cifrado::copiar(clave_de_segundo_paso().bytes()));
    servidor_->clave_de_archivos(ventrik::cifrado::copiar(clave_de_segundo_paso().bytes()));
    servidor_->clave_de_invitaciones(ventrik::cifrado::copiar(clave_de_segundo_paso().bytes()));
    REQUIRE(servidor_->escuchar());
    hilo_ = std::thread([this] { servidor_->correr(seguir_); });
  }
  ~ServidorDePrueba() {
    seguir_ = false;
    hilo_.join();
  }
  ServidorDePrueba(const ServidorDePrueba&) = delete;
  ServidorDePrueba& operator=(const ServidorDePrueba&) = delete;

  ventrik::red::Direccion direccion() const {
    auto donde = escuchar_;
    donde.puerto = servidor_->puerto();
    return donde;
  }
  const ventrik::cifrado::Huella& huella() const { return identidad_.huella(); }
  int cuantos(Evento evento) const { return eventos_[static_cast<std::size_t>(evento)].load(); }
  std::string detalle(Evento evento) const {
    const std::lock_guard<std::mutex> candado(candado_);
    return detalles_[static_cast<std::size_t>(evento)];
  }

 private:
  std::optional<ventrik::cifrado::IdentidadServidor> propia_;
  ventrik::cifrado::IdentidadServidor& identidad_;
  ventrik::red::Direccion escuchar_;
  std::array<std::atomic<int>, 48> eventos_{};
  mutable std::mutex candado_;
  std::array<std::string, 48> detalles_{};
  std::atomic<bool> seguir_{true};
  std::unique_ptr<ventrik::servidor::Servidor> servidor_;
  std::thread hilo_;
};

}
