#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/codigo_dueno.h"
#include "common/cifrado/tls.h"
#include "common/protocol/marcos.h"
#include "common/protocol/pedidos.h"
#include "common/red/red.h"
#include "common/version.h"
#include "identidad_de_prueba.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

namespace prueba {
using namespace ventrik::protocolo;

class ClienteManual {
 public:
  explicit ClienteManual(const ServidorDePrueba& servidor) : ClienteManual(servidor, servidor.direccion()) {}
  ClienteManual(const ServidorDePrueba& servidor, const ventrik::red::Direccion& destino)
      : ClienteManual(servidor, ventrik::red::conectar(destino, 2s)) {}
  ClienteManual(const ServidorDePrueba& servidor, ventrik::red::Socket canal)
      : config_(ventrik::cifrado::ConfigTls::para_programa()), canal_(std::move(canal)) {
    REQUIRE(config_);
    REQUIRE(canal_.valido());
    tls_ = std::make_unique<ventrik::cifrado::SesionTls>(*config_, canal_.get());
    tls_->exigir_huella(servidor.huella());
    const auto hasta = std::chrono::steady_clock::now() + 5s;
    for (auto paso = tls_->apreton(); paso != ventrik::cifrado::Paso::listo; paso = tls_->apreton()) {
      REQUIRE((paso == ventrik::cifrado::Paso::esperar_lectura || paso == ventrik::cifrado::Paso::esperar_escritura));
      REQUIRE(std::chrono::steady_clock::now() < hasta);
      ventrik::red::esperar(canal_, paso == ventrik::cifrado::Paso::esperar_lectura,
                            paso == ventrik::cifrado::Paso::esperar_escritura, 100ms);
    }
    Escritor hola;
    escribir(hola, Hola{ventrik::kProtocoloMinimo, ventrik::kProtocoloMaximo, ventrik::kVersionPrograma, 0});
    mandar_crudo(TipoMensaje::hola, hola.datos());
    const auto bienvenida = leer(5s);
    REQUIRE(bienvenida);
    REQUIRE(bienvenida->tipo == static_cast<std::uint16_t>(TipoMensaje::bienvenida));
    const auto leida = leer_bienvenida(bienvenida->cuerpo);
    REQUIRE(leida);
    protocolo_ = leida->protocolo;
    const auto cadena = leer(5s);
    REQUIRE(cadena);
    REQUIRE(cadena->tipo == static_cast<std::uint16_t>(TipoMensaje::cadena_de_claves));
    REQUIRE(tls_->valor_para_identidad(valor_));
    huella_ = servidor.huella().bytes();
  }

  template <typename Mensaje>
  void mandar(const Mensaje& mensaje) {
    std::vector<std::uint8_t> marco;
    REQUIRE(armar_mensaje(mensaje, marco));
    enviar(marco);
  }

  void mandar_crudo(TipoMensaje tipo, gsl::span<const std::uint8_t> cuerpo) {
    std::vector<std::uint8_t> marco;
    REQUIRE(armar_marco(static_cast<std::uint16_t>(tipo), cuerpo, marco));
    enviar(marco);
  }

  bool presentarse(const std::string& nombre, const std::optional<ventrik::cifrado::CodigoDueno>& codigo = std::nullopt) {
    presentar(nombre, {}, codigo);
    for (auto marco = leer(5s); marco; marco = leer(5s)) {
      if (marco->tipo == static_cast<std::uint16_t>(TipoMensaje::presentado)) {
        return true;
      }
      if (marco->tipo == static_cast<std::uint16_t>(TipoMensaje::presentacion_rechazada)) {
        return false;
      }
    }
    return false;
  }

  std::optional<PresentacionRechazada> entrar(const std::string& nombre, const std::string& contrasena = {},
                                              const std::optional<ventrik::cifrado::CodigoDueno>& codigo = std::nullopt) {
    presentar(nombre, contrasena, codigo);
    return respuesta();
  }

  void presentar(const std::string& nombre, const std::string& contrasena = {},
                 const std::optional<ventrik::cifrado::CodigoDueno>& codigo = std::nullopt) {
    const auto identidad = identidad_de(nombre);
    Presentarse presentarse{nombre, {}};
    if (codigo) {
      presentarse.codigo_dueno = codigo->bytes();
    }
    presentarse.contrasena = contrasena;
    presentarse.clave = identidad->publica();
    const auto firma = identidad->firmar(lo_que_se_firma(presentarse, protocolo_, huella_, valor_));
    REQUIRE(firma);
    presentarse.firma = *firma;
    mandar(presentarse);
  }

  std::optional<PresentacionRechazada> respuesta() {
    for (auto marco = leer(10s); marco; marco = leer(10s)) {
      if (marco->tipo == static_cast<std::uint16_t>(TipoMensaje::presentado)) {
        return std::nullopt;
      }
      if (marco->tipo == static_cast<std::uint16_t>(TipoMensaje::presentacion_rechazada)) {
        auto rechazo = leer_mensaje<PresentacionRechazada>(marco->cuerpo);
        REQUIRE(rechazo);
        return rechazo;
      }
    }
    FAIL("el servidor no contestó la presentación");
    return std::nullopt;
  }

  template <typename Mensaje>
  std::optional<Mensaje> esperar(std::chrono::milliseconds limite = 5s) {
    const auto hasta = std::chrono::steady_clock::now() + limite;
    while (std::chrono::steady_clock::now() < hasta) {
      const auto marco =
          leer(std::chrono::duration_cast<std::chrono::milliseconds>(hasta - std::chrono::steady_clock::now()));
      if (!marco) {
        return std::nullopt;
      }
      if (marco->tipo == static_cast<std::uint16_t>(Mensaje::kTipo)) {
        return leer_mensaje<Mensaje>(marco->cuerpo);
      }
    }
    return std::nullopt;
  }

  std::optional<Negado> negado_de(TipoMensaje pedido) {
    const auto hasta = std::chrono::steady_clock::now() + 5s;
    while (std::chrono::steady_clock::now() < hasta) {
      const auto negado = esperar<Negado>(std::chrono::duration_cast<std::chrono::milliseconds>(
          hasta - std::chrono::steady_clock::now()));
      if (!negado || negado->pedido == pedido) {
        return negado;
      }
    }
    return std::nullopt;
  }

  bool cortada(std::chrono::milliseconds limite = 5s) {
    const auto hasta = std::chrono::steady_clock::now() + limite;
    while (!cortada_ && std::chrono::steady_clock::now() < hasta) {
      leer(std::chrono::duration_cast<std::chrono::milliseconds>(hasta - std::chrono::steady_clock::now()));
    }
    return cortada_;
  }

  bool exportar(gsl::span<const std::uint8_t> contexto, gsl::span<std::uint8_t> salida) {
    return tls_->exportar(contexto, salida);
  }

 private:
  void enviar(gsl::span<const std::uint8_t> datos) {
    const auto hasta = std::chrono::steady_clock::now() + 5s;
    while (!datos.empty()) {
      std::size_t escritos = 0;
      const auto paso = tls_->escribir(datos, escritos);
      REQUIRE(paso != ventrik::cifrado::Paso::cerrado);
      REQUIRE(std::chrono::steady_clock::now() < hasta);
      datos = datos.subspan(escritos);
      if (!datos.empty()) {
        ventrik::red::esperar(canal_, paso == ventrik::cifrado::Paso::esperar_lectura,
                              paso != ventrik::cifrado::Paso::esperar_lectura, 100ms);
      }
    }
  }

  std::optional<Marco> leer(std::chrono::milliseconds limite) {
    const auto hasta = std::chrono::steady_clock::now() + limite;
    while (!cortada_) {
      gsl::span<const std::uint8_t> pendientes(guardado_);
      if (auto marco = ensamblador_.siguiente(pendientes)) {
        guardado_.erase(guardado_.begin(), guardado_.end() - static_cast<std::ptrdiff_t>(pendientes.size()));
        return marco;
      }
      guardado_.clear();
      std::array<std::uint8_t, 4096> buffer{};
      std::size_t leidos = 0;
      const auto paso = tls_->leer(buffer, leidos);
      if (paso == ventrik::cifrado::Paso::listo) {
        guardado_.insert(guardado_.end(), buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>(leidos));
        continue;
      }
      if (paso == ventrik::cifrado::Paso::cerrado || paso == ventrik::cifrado::Paso::error) {
        cortada_ = true;
        break;
      }
      if (std::chrono::steady_clock::now() >= hasta) {
        break;
      }
      ventrik::red::esperar(canal_, true, paso == ventrik::cifrado::Paso::esperar_escritura, 50ms);
    }
    return std::nullopt;
  }

  std::unique_ptr<ventrik::cifrado::ConfigTls> config_;
  ventrik::red::Socket canal_;
  std::unique_ptr<ventrik::cifrado::SesionTls> tls_;
  Ensamblador ensamblador_{kMaximoCuerpo};
  std::vector<std::uint8_t> guardado_;
  std::uint16_t protocolo_ = 0;
  std::array<std::uint8_t, kBytesValorDeConexion> valor_{};
  ventrik::cifrado::Huella::Bytes huella_{};
  bool cortada_ = false;
};
}
