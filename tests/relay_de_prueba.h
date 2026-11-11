#pragma once

#include <algorithm>
#include <cstdint>
#include <string_view>
#include <vector>

#include "common/protocol/marcos.h"
#include "common/protocol/pedidos.h"
#include "common/textos.h"
#include "relay/relay.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

namespace prueba {

inline ventrik::relay::OpcionesRelay opciones_de_relay_de_prueba() {
  ventrik::relay::OpcionesRelay opciones;
  opciones.escuchar = {kLocal, 0};
  opciones.dificultad = 4;
  opciones.dificultad_alta = 4;
  opciones.servidores_por_ip = 64;
  opciones.servidores_por_bloque = 64;
  opciones.servidores_por_bloque_48 = 64;
  opciones.anotaciones_por_minuto = 600;
  opciones.consultas_por_ip = 64;
  opciones.otras_por_ip = 64;
  opciones.medias_por_ip = 64;
  opciones.probar_esta_pc = true;
  opciones.proteccion = ventrik::servidor::OpcionesProteccion{200, 200, 400, 400, 1000};
  return opciones;
}

class RelayDePrueba {
 public:
  explicit RelayDePrueba(ventrik::relay::OpcionesRelay opciones = opciones_de_relay_de_prueba())
      : identidad_(identidad_nueva()),
        registro_(ventrik::idioma_de_windows(), [this](const std::string& linea) {
          const std::lock_guard<std::mutex> candado(candado_);
          lineas_.push_back(linea);
        }) {
    relay_ = std::make_unique<ventrik::relay::Relay>(identidad_, std::move(opciones), registro_);
    REQUIRE(relay_->escuchar());
    hilo_ = std::thread([this] { relay_->correr(seguir_); });
  }
  ~RelayDePrueba() {
    seguir_ = false;
    relay_->despertar();
    hilo_.join();
  }
  RelayDePrueba(const RelayDePrueba&) = delete;
  RelayDePrueba& operator=(const RelayDePrueba&) = delete;

  ventrik::relay::Relay& el_relay() { return *relay_; }
  const ventrik::cifrado::IdentidadServidor& identidad() const { return identidad_; }
  std::uint16_t puerto() const { return relay_->puerto(); }
  const ventrik::cifrado::Huella& huella() const { return relay_->huella(); }
  bool registro_tiene(std::string_view parte) const {
    const std::lock_guard<std::mutex> candado(candado_);
    return std::any_of(lineas_.begin(), lineas_.end(),
                       [parte](const std::string& linea) { return linea.find(parte) != std::string::npos; });
  }

 private:
  ventrik::cifrado::IdentidadServidor identidad_;
  mutable std::mutex candado_;
  std::vector<std::string> lineas_;
  ventrik::relay::RegistroDelRelay registro_;
  std::atomic<bool> seguir_{true};
  std::unique_ptr<ventrik::relay::Relay> relay_;
  std::thread hilo_;
};

class ConsultaDePrueba {
 public:
  ConsultaDePrueba(std::uint16_t puerto, const ventrik::cifrado::Huella& huella)
      : config_(ventrik::cifrado::ConfigTls::para_programa()),
        canal_(ventrik::red::conectar({kLocal, puerto}, std::chrono::milliseconds(2000))) {
    REQUIRE(config_);
    REQUIRE(canal_.valido());
    tls_ = std::make_unique<ventrik::cifrado::SesionTls>(*config_, canal_.get());
    tls_->exigir_huella(huella);
    const auto hasta = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    for (auto paso = tls_->apreton(); paso != ventrik::cifrado::Paso::listo; paso = tls_->apreton()) {
      REQUIRE(((paso == ventrik::cifrado::Paso::esperar_lectura || paso == ventrik::cifrado::Paso::esperar_escritura) &&
               std::chrono::steady_clock::now() < hasta));
      ventrik::red::esperar(canal_, paso == ventrik::cifrado::Paso::esperar_lectura,
                            paso == ventrik::cifrado::Paso::esperar_escritura, std::chrono::milliseconds(100));
    }
  }

  const ventrik::cifrado::SesionTls& tls() const { return *tls_; }

  template <typename Mensaje>
  void mandar(const Mensaje& mensaje) {
    std::vector<std::uint8_t> marco;
    REQUIRE(ventrik::protocolo::armar_mensaje(mensaje, marco));
    gsl::span<const std::uint8_t> datos(marco);
    while (!datos.empty()) {
      std::size_t escritos = 0;
      const auto paso = tls_->escribir(datos, escritos);
      REQUIRE((paso != ventrik::cifrado::Paso::cerrado && paso != ventrik::cifrado::Paso::error));
      datos = datos.subspan(escritos);
      if (!datos.empty()) {
        ventrik::red::esperar(canal_, paso == ventrik::cifrado::Paso::esperar_lectura,
                              paso != ventrik::cifrado::Paso::esperar_lectura, std::chrono::milliseconds(50));
      }
    }
  }

  template <typename Mensaje>
  bool intentar(const Mensaje& mensaje) {
    std::vector<std::uint8_t> marco;
    if (!ventrik::protocolo::armar_mensaje(mensaje, marco)) return false;
    std::size_t escritos = 0;
    const auto paso = tls_->escribir(marco, escritos);
    return paso != ventrik::cifrado::Paso::cerrado && paso != ventrik::cifrado::Paso::error && escritos == marco.size();
  }

  template <typename Mensaje>
  std::optional<Mensaje> esperar(std::chrono::milliseconds plazo = std::chrono::seconds(5)) {
    const auto hasta = std::chrono::steady_clock::now() + plazo;
    while (std::chrono::steady_clock::now() < hasta) {
      gsl::span<const std::uint8_t> pendientes(guardado_);
      if (const auto marco = ensamblador_.siguiente(pendientes)) {
        guardado_.erase(guardado_.begin(), guardado_.end() - static_cast<std::ptrdiff_t>(pendientes.size()));
        if (marco->tipo == static_cast<std::uint16_t>(Mensaje::kTipo)) {
          return ventrik::protocolo::leer_mensaje<Mensaje>(marco->cuerpo);
        }
        continue;
      }
      guardado_.clear();
      std::array<std::uint8_t, 16384> recibido{};
      std::size_t leidos = 0;
      const auto paso = tls_->leer(recibido, leidos);
      if (paso == ventrik::cifrado::Paso::listo) {
        guardado_.insert(guardado_.end(), recibido.begin(), recibido.begin() + static_cast<std::ptrdiff_t>(leidos));
        continue;
      }
      if (paso == ventrik::cifrado::Paso::cerrado || paso == ventrik::cifrado::Paso::error) {
        return std::nullopt;
      }
      ventrik::red::esperar(canal_, true, paso == ventrik::cifrado::Paso::esperar_escritura,
                            std::chrono::milliseconds(50));
    }
    return std::nullopt;
  }

 private:
  std::unique_ptr<ventrik::cifrado::ConfigTls> config_;
  ventrik::red::Socket canal_;
  std::unique_ptr<ventrik::cifrado::SesionTls> tls_;
  ventrik::protocolo::Ensamblador ensamblador_{ventrik::protocolo::kMaximoCuerpo};
  std::vector<std::uint8_t> guardado_;
};

}
