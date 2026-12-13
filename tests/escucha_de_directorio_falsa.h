#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

#include "common/cifrado/tls.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/marcos.h"
#include "common/protocol/relay.h"
#include "programa_falso_relay.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

namespace prueba {

struct GuionDelDirectorio {
  std::optional<ventrik::protocolo::DirectorioNegado> negar_el_pedido;
  bool contestar_ip_al_pedir_prueba = false;
  bool callar = false;
  ventrik::protocolo::ResultadoDePrueba resultado = ventrik::protocolo::ResultadoDePrueba::anda;
};

class EscuchaDeDirectorioFalsa {
 public:
  explicit EscuchaDeDirectorioFalsa(GuionDelDirectorio guion = {})
      : guion_(std::move(guion)), identidad_(identidad_nueva()), escucha_(ventrik::red::escuchar({kLocal, 0})) {
    REQUIRE(escucha_.valido());
    const auto donde = ventrik::red::direccion_local(escucha_);
    REQUIRE(donde);
    donde_ = *donde;
    hilo_ = std::thread([this] { correr(); });
  }
  ~EscuchaDeDirectorioFalsa() {
    seguir_ = false;
    if (hilo_.joinable()) {
      hilo_.join();
    }
  }
  EscuchaDeDirectorioFalsa(const EscuchaDeDirectorioFalsa&) = delete;
  EscuchaDeDirectorioFalsa& operator=(const EscuchaDeDirectorioFalsa&) = delete;

  ventrik::protocolo::RelayConocido conocido() const {
    ventrik::protocolo::RelayConocido directorio;
    directorio.nombre = "D1";
    directorio.camino.tipo = ventrik::protocolo::TipoDeCamino::ipv4;
    directorio.camino.direccion = donde_;
    directorio.huella = identidad_.huella().bytes();
    return directorio;
  }

  std::vector<std::uint16_t> tipos() const {
    std::lock_guard<std::mutex> candado(candado_);
    return tipos_;
  }
  std::optional<std::uint16_t> puerto_pedido() const {
    std::lock_guard<std::mutex> candado(candado_);
    return puerto_pedido_;
  }
  int conexiones() const { return conexiones_; }

 private:
  void correr() {
    while (seguir_) {
      paso();
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  }

  void paso() {
    if (!punta_) {
      bool fallo = false;
      if (auto aceptado = ventrik::red::aceptar(escucha_, fallo)) {
        punta_ = std::make_unique<PuntaTls>(std::move(aceptado->first),
                                            ventrik::cifrado::ConfigTls::para_servidor(identidad_));
        ++conexiones_;
      }
      return;
    }
    if (!punta_->apretar()) {
      return;
    }
    std::vector<std::uint8_t> llego;
    punta_->recibir(llego);
    gsl::span<const std::uint8_t> resto(llego);
    while (auto marco = ensamblador_.siguiente(resto)) {
      {
        std::lock_guard<std::mutex> candado(candado_);
        tipos_.push_back(marco->tipo);
      }
      atender(*marco);
    }
  }

  void atender(const ventrik::protocolo::Marco& marco) {
    using ventrik::protocolo::TipoMensaje;
    const auto tipo = static_cast<TipoMensaje>(marco.tipo);
    if (guion_.callar) {
      return;
    }
    if (tipo == TipoMensaje::relay_pedir_ip) {
      mandar_ip();
    } else if (tipo == TipoMensaje::relay_pedir_prueba) {
      const auto pedido = ventrik::protocolo::leer_mensaje<ventrik::protocolo::RelayPedirPrueba>(
          gsl::span<const std::uint8_t>(marco.cuerpo));
      if (pedido) {
        std::lock_guard<std::mutex> candado(candado_);
        puerto_pedido_ = pedido->puerto;
      }
      if (guion_.negar_el_pedido) {
        mandar(*guion_.negar_el_pedido);
      } else if (guion_.contestar_ip_al_pedir_prueba) {
        mandar_ip();
      } else {
        ventrik::protocolo::RelayNumeroDePrueba numero;
        numero.numero.fill(5);
        mandar(numero);
      }
    } else if (tipo == TipoMensaje::relay_probar) {
      ventrik::protocolo::RelayResultadoDePrueba resultado;
      resultado.tcp = guion_.resultado;
      resultado.udp = guion_.resultado;
      mandar(resultado);
    }
  }

  void mandar_ip() {
    ventrik::protocolo::RelayIp ip;
    ip.ip = {kLocal, 0};
    mandar(ip);
  }

  template <typename Mensaje>
  void mandar(const Mensaje& mensaje) {
    std::vector<std::uint8_t> bytes;
    if (!ventrik::protocolo::armar_mensaje(mensaje, bytes)) {
      return;
    }
    std::size_t hecho = 0;
    punta_->mandar(bytes, hecho);
  }

  GuionDelDirectorio guion_;
  ventrik::cifrado::IdentidadServidor identidad_;
  ventrik::red::Socket escucha_;
  ventrik::red::Direccion donde_;
  std::unique_ptr<PuntaTls> punta_;
  ventrik::protocolo::Ensamblador ensamblador_;
  mutable std::mutex candado_;
  std::vector<std::uint16_t> tipos_;
  std::optional<std::uint16_t> puerto_pedido_;
  std::atomic<int> conexiones_{0};
  std::atomic<bool> seguir_{true};
  std::thread hilo_;
};

}
