#pragma once

#include <deque>

#include "common/cifrado/clave.h"
#include "programa_falso_relay.h"

namespace prueba {

class CanalDeRelay {
 public:
  CanalDeRelay(std::uint16_t puerto, const ventrik::cifrado::Huella& huella, const ventrik::red::Direccion* origen = nullptr)
      : punta_(ventrik::red::conectar({kLocal, puerto}, std::chrono::milliseconds(2000), nullptr, origen),
               ventrik::cifrado::ConfigTls::para_programa()) {
    REQUIRE(punta_.valida());
    punta_.tls().exigir_huella(huella);
    for (const auto hasta = Reloj::now() + std::chrono::seconds(5); !punta_.apretar() && punta_.viva() && Reloj::now() < hasta;) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    REQUIRE(punta_.apretar());
  }
  template <typename Mensaje>
  void mandar(const Mensaje& mensaje) {
    std::vector<std::uint8_t> marco;
    REQUIRE(ventrik::protocolo::armar_mensaje(mensaje, marco));
    std::size_t hecho = 0;
    for (const auto hasta = Reloj::now() + std::chrono::seconds(5); hecho < marco.size() && Reloj::now() < hasta;) {
      REQUIRE(punta_.mandar(marco, hecho));
    }
  }
  template <typename Mensaje>
  std::optional<Mensaje> esperar(std::chrono::milliseconds plazo = std::chrono::seconds(5)) {
    for (const auto hasta = Reloj::now() + plazo;;) {
      const bool viva = juntar();
      bool hay_negado = false;
      for (auto it = marcos_.begin(); it != marcos_.end(); ++it) {
        if (it->tipo == static_cast<std::uint16_t>(Mensaje::kTipo)) {
          auto leido = ventrik::protocolo::leer_mensaje<Mensaje>(it->cuerpo);
          marcos_.erase(it);
          return leido;
        }
        hay_negado = hay_negado || it->tipo == static_cast<std::uint16_t>(ventrik::protocolo::RelayNegado::kTipo);
      }
      if (hay_negado || !viva || Reloj::now() >= hasta) return std::nullopt;
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
  }
  bool sincronizar() {
    mandar(ventrik::protocolo::RelayPedirIp{});
    return esperar<ventrik::protocolo::RelayIp>().has_value();
  }
  bool esperar_corte(std::chrono::milliseconds plazo = std::chrono::seconds(3)) {
    for (const auto hasta = Reloj::now() + plazo; Reloj::now() < hasta;) {
      if (!juntar()) return true;
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return false;
  }
 private:
  bool juntar() {
    const bool viva = punta_.recibir(guardado_);
    gsl::span<const std::uint8_t> pendientes(guardado_);
    while (auto marco = ensamblador_.siguiente(pendientes)) marcos_.push_back(std::move(*marco));
    guardado_.clear();
    return viva;
  }

  PuntaTls punta_;
  ventrik::protocolo::Ensamblador ensamblador_{ventrik::protocolo::kMaximoCuerpo};
  std::vector<std::uint8_t> guardado_;
  std::deque<ventrik::protocolo::Marco> marcos_;
};

inline ventrik::protocolo::RelayAnotar anotacion(const ventrik::cifrado::IdentidadServidor& quien,
                                                 const ventrik::cifrado::Huella& huella_relay,
                                                 const ventrik::protocolo::RelayDesafio& desafio) {
  ventrik::protocolo::RelayAnotar anotar;
  anotar.clave = quien.firmante().publica();
  const auto firma = quien.firmante().firmar(ventrik::protocolo::lo_que_firma_el_servidor(huella_relay.bytes(), desafio.desafio));
  REQUIRE(firma);
  anotar.firma = *firma;
  const auto huella = ventrik::cifrado::huella_de_publica(anotar.clave);
  REQUIRE(huella);
  while (!ventrik::protocolo::prueba_de_trabajo_valida(desafio.desafio, huella->bytes(), anotar.prueba_de_trabajo, desafio.dificultad)) {
    ++anotar.prueba_de_trabajo;
  }
  return anotar;
}

class ServidorFalso {
 public:
  ServidorFalso(std::uint16_t puerto, const ventrik::cifrado::Huella& huella_relay,
                ventrik::cifrado::IdentidadServidor identidad = identidad_nueva())
      : identidad_(std::move(identidad)), puerto_(puerto), huella_relay_(huella_relay), canal_(puerto, huella_relay) {}

  CanalDeRelay& canal() { return canal_; }
  const ventrik::cifrado::Huella& huella() const { return identidad_.huella(); }
  std::optional<ventrik::protocolo::RelayAnotado> anotarse() {
    const auto desafio = canal_.esperar<ventrik::protocolo::RelayDesafio>();
    if (!desafio) return std::nullopt;
    canal_.mandar(anotacion(identidad_, huella_relay_, *desafio));
    auto anotado = canal_.esperar<ventrik::protocolo::RelayAnotado>();
    if (anotado) testigo_ = canal_.esperar<ventrik::protocolo::RelayTestigo>();
    return anotado && testigo_ ? anotado : std::nullopt;
  }
  std::optional<ventrik::protocolo::RelayPersonaNueva> esperar_persona(std::chrono::milliseconds plazo = std::chrono::seconds(3)) {
    return canal_.esperar<ventrik::protocolo::RelayPersonaNueva>(plazo);
  }
  std::unique_ptr<PuntaTls> abrir_datos(const ventrik::protocolo::Pase32& pase, const ventrik::red::Direccion* origen = nullptr) {
    auto socket = ventrik::red::conectar({kLocal, puerto_}, std::chrono::milliseconds(2000), nullptr, origen);
    REQUIRE(socket.valido());
    REQUIRE(mandar_crudo(socket, ventrik::protocolo::armar_saludo({ventrik::protocolo::ClaseDeSaludo::datos, pase})));
    auto punta = std::make_unique<PuntaTls>(std::move(socket), ventrik::cifrado::ConfigTls::para_servidor(identidad_));
    REQUIRE(punta->valida());
    return punta;
  }
  template <typename Mensaje>
  bool pedir(const Mensaje& mensaje) {
    canal_.mandar(mensaje);
    return canal_.sincronizar();
  }
  bool abrir_voz() {
    udp_ = ventrik::red::abrir_udp({kLocal, 0});
    REQUIRE((udp_.valido() && testigo_));
    REQUIRE(ventrik::red::enviar_a(udp_, {kLocal, puerto_}, ventrik::protocolo::armar_control_udp({ventrik::protocolo::TipoDeControlUdp::testigo, testigo_->testigo})));
    const auto llego = recibir_udp(udp_);
    const auto ida = llego ? ventrik::protocolo::leer_control_udp(*llego) : std::nullopt;
    if (!ida || ida->tipo != ventrik::protocolo::TipoDeControlUdp::ida_y_vuelta) return false;
    return ventrik::red::enviar_a(udp_, {kLocal, puerto_}, ventrik::protocolo::armar_control_udp({ventrik::protocolo::TipoDeControlUdp::eco, ida->valor}));
  }
  const ventrik::red::Socket& udp() const { return udp_; }
  std::uint16_t puerto_del_relay() const { return puerto_; }

 private:
  ventrik::cifrado::IdentidadServidor identidad_;
  std::uint16_t puerto_;
  ventrik::cifrado::Huella huella_relay_;
  CanalDeRelay canal_;
  std::optional<ventrik::protocolo::RelayTestigo> testigo_;
  ventrik::red::Socket udp_;
};

}
