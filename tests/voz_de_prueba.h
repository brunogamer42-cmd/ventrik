#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "common/cifrado/tls.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/relay.h"
#include <doctest/doctest.h>

namespace voz_de_prueba {

using Salida = std::function<void(const ventrik::red::Direccion&, gsl::span<const std::uint8_t>)>;

class ClienteDeVoz {
 public:
  ClienteDeVoz(const ventrik::protocolo::ClaveVoz& clave, gsl::span<const std::uint8_t> psk,
               const ventrik::red::Direccion& servidor, Salida salida_nueva)
      : numero(clave.numero),
        salida(std::move(salida_nueva)),
        config_(ventrik::cifrado::ConfigTls::para_voz_programa(clave.identidad, psk)),
        enviar_([this](const ventrik::red::Direccion& destino, gsl::span<const std::uint8_t> registro) {
          std::vector<std::uint8_t> datagrama;
          REQUIRE(ventrik::protocolo::poner_numero(numero, registro, datagrama));
          ++enviados;
          salida(destino, datagrama);
        }),
        sesion_(std::make_unique<ventrik::cifrado::SesionTls>(*config_, enviar_, servidor)) {}

  ClienteDeVoz(const ClienteDeVoz&) = delete;
  ClienteDeVoz& operator=(const ClienteDeVoz&) = delete;

  void avanzar() {
    if (!listo) {
      listo = sesion_->apreton() == ventrik::cifrado::Paso::listo;
    }
  }

  void cambiar_destino(const ventrik::red::Direccion& destino) { sesion_->cambiar_otro(destino); }

  void llegar(const ventrik::red::Direccion& desde, gsl::span<const std::uint8_t> datos) {
    using namespace ventrik::protocolo;
    const auto separado = separar_numero(datos);
    if (!separado || separado->numero != numero) {
      ++ajenos;
      return;
    }
    if (const auto control = leer_control_de_voz(separado->resto)) {
      controles.push_back(*control);
      if (control->tipo == TipoDeControlUdp::ida_y_vuelta) {
        const auto eco = armar_control_de_voz(numero, ControlUdp{TipoDeControlUdp::eco, control->valor});
        REQUIRE(!eco.empty());
        salida(desde, eco);
      }
      return;
    }
    sesion_->entregar(separado->resto);
    if (!listo) {
      avanzar();
      return;
    }
    std::array<std::uint8_t, kMaximoDatagrama> leido{};
    std::size_t largo = 0;
    while (sesion_->leer(leido, largo) == ventrik::cifrado::Paso::listo) {
      const auto marco = separar_datagrama(gsl::span<const std::uint8_t>(leido).first(largo));
      REQUIRE(marco);
      if (const auto bajada = leer_mensaje<MedioBajada>(marco->cuerpo)) {
        recibidas.push_back(*bajada);
      } else if (const auto pong = leer_mensaje<Pong>(marco->cuerpo)) {
        pongs.push_back(pong->marca);
      }
    }
  }

  template <typename Mensaje>
  void mandar(const Mensaje& mensaje) {
    std::vector<std::uint8_t> datagrama;
    REQUIRE(ventrik::protocolo::armar_datagrama(mensaje, datagrama));
    mandar_crudo(datagrama);
  }

  void mandar_crudo(const std::vector<std::uint8_t>& datagrama) {
    std::size_t escritos = 0;
    REQUIRE(sesion_->escribir(datagrama, escritos) == ventrik::cifrado::Paso::listo);
  }

  std::uint64_t numero = 0;
  Salida salida;
  std::size_t enviados = 0;
  std::size_t ajenos = 0;
  bool listo = false;
  std::vector<ventrik::protocolo::MedioBajada> recibidas;
  std::vector<std::uint64_t> pongs;
  std::vector<ventrik::protocolo::ControlUdp> controles;

 private:
  std::unique_ptr<ventrik::cifrado::ConfigTls> config_;
  ventrik::cifrado::EnviarDatagrama enviar_;
  std::unique_ptr<ventrik::cifrado::SesionTls> sesion_;
};

}
