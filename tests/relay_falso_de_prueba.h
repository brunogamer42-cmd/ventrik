#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include <gsl/gsl>

#include "caminos_de_prueba.h"
#include "common/cifrado/clave.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/ping_publico.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "relay/enchufes.h"
#include <doctest/doctest.h>

namespace relay_falso {

using ventrik::cifrado::Clave;
using ventrik::cifrado::Huella;

class RelayFalsoDeComprobacion {
 public:
  explicit RelayFalsoDeComprobacion(int numero_de_huella = 77, bool mudo = false)
      : numero_de_huella_(numero_de_huella),
        mudo_(mudo),
        escucha_(ventrik::red::escuchar(ventrik::red::Direccion{0x7F000001, 0})) {
    REQUIRE(escucha_.valido());
    const auto local = ventrik::red::direccion_local(escucha_);
    REQUIRE(local.has_value());
    puerto_ = local->puerto;
    hilo_ = std::thread([this] { correr(); });
  }
  ~RelayFalsoDeComprobacion() {
    seguir_ = false;
    hilo_.join();
  }
  RelayFalsoDeComprobacion(const RelayFalsoDeComprobacion&) = delete;
  RelayFalsoDeComprobacion& operator=(const RelayFalsoDeComprobacion&) = delete;

  std::uint16_t puerto() const { return puerto_; }
  Huella::Bytes huella() const { return caminos_de_prueba::huella_de(static_cast<std::uint8_t>(numero_de_huella_)); }
  std::size_t comprobaciones() const { return comprobaciones_; }

  void conocer(const Huella::Bytes& huella_del_servidor, std::shared_ptr<const Clave> clave) {
    const std::lock_guard<std::mutex> candado(candado_);
    claves_[huella_del_servidor] = std::move(clave);
  }

 private:
  using Reloj = std::chrono::steady_clock;

  static bool leer_exacto(const ventrik::red::Socket& canal, gsl::span<std::uint8_t> destino) {
    const auto hasta = Reloj::now() + std::chrono::seconds(3);
    std::size_t tengo = 0;
    while (tengo < destino.size()) {
      if (Reloj::now() >= hasta) {
        return false;
      }
      const auto leido = ventrik::relay::recibir_tcp(canal, destino.subspan(tengo));
      if (leido.estado == ventrik::relay::Lectura::cerrado) {
        return false;
      }
      if (leido.estado == ventrik::relay::Lectura::datos) {
        tengo += leido.largo;
        continue;
      }
      ventrik::red::esperar(canal, true, false, std::chrono::milliseconds(50));
    }
    return true;
  }

  static void enviar_todo(const ventrik::red::Socket& canal, gsl::span<const std::uint8_t> datos) {
    const auto hasta = Reloj::now() + std::chrono::seconds(3);
    while (!datos.empty() && Reloj::now() < hasta) {
      const auto escritos = ventrik::relay::enviar_tcp(canal, datos);
      if (!escritos) {
        return;
      }
      datos = datos.subspan(*escritos);
      if (!datos.empty()) {
        ventrik::red::esperar(canal, false, true, std::chrono::milliseconds(20));
      }
    }
  }

  std::shared_ptr<const Clave> clave_de(const Huella::Bytes& huella_del_servidor) {
    const std::lock_guard<std::mutex> candado(candado_);
    const auto it = claves_.find(huella_del_servidor);
    return it == claves_.end() ? nullptr : it->second;
  }

  void atender(const ventrik::red::Socket& canal) {
    std::array<std::uint8_t, ventrik::protocolo::kBytesSaludoBinario> saludo_crudo{};
    if (!leer_exacto(canal, saludo_crudo)) {
      return;
    }
    const auto saludo = ventrik::protocolo::leer_saludo(saludo_crudo);
    if (!saludo || saludo->clase != ventrik::protocolo::ClaseDeSaludo::puente) {
      return;
    }
    std::array<std::uint8_t, ventrik::protocolo::kBytesPedidoDeComprobacion> pedido_crudo{};
    if (!leer_exacto(canal, pedido_crudo)) {
      return;
    }
    const auto pedido = ventrik::protocolo::leer_pedido_de_comprobacion(pedido_crudo);
    if (!pedido) {
      return;
    }
    Huella::Bytes buscada{};
    std::copy(saludo->valor.begin(), saludo->valor.end(), buscada.begin());
    const auto clave = clave_de(buscada);
    if (!clave) {
      return;
    }
    const auto firma = clave->firmar(
        ventrik::protocolo::lo_que_se_firma(ventrik::protocolo::kEtiquetaComprobacion, pedido->huella, pedido->desafio));
    if (!firma) {
      return;
    }
    const auto respuesta = ventrik::protocolo::armar_respuesta_de_comprobacion(*firma);
    enviar_todo(canal, respuesta);
    ++comprobaciones_;
  }

  void correr() {
    while (seguir_) {
      ventrik::red::esperar(escucha_, true, false, std::chrono::milliseconds(20));
      bool fallo = false;
      auto llegada = ventrik::red::aceptar(escucha_, fallo);
      if (llegada && mudo_) {
        callados_.push_back(std::move(llegada->first));
      } else if (llegada) {
        atender(llegada->first);
      }
    }
  }

  int numero_de_huella_;
  bool mudo_;
  std::vector<ventrik::red::Socket> callados_;
  ventrik::red::Socket escucha_;
  std::uint16_t puerto_ = 0;
  std::mutex candado_;
  std::map<Huella::Bytes, std::shared_ptr<const Clave>> claves_;
  std::atomic<std::size_t> comprobaciones_{0};
  std::atomic<bool> seguir_{true};
  std::thread hilo_;
};

}
