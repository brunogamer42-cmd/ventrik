#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <vector>

#include "common/cifrado/huella.h"
#include "common/cifrado/identidad.h"
#include "common/cifrado/tls.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "relay/codigos.h"
#include "relay/consultas.h"
#include "relay/cuentas.h"
#include "relay/enchufes.h"
#include "relay/listos.h"
#include "relay/opciones.h"
#include "relay/prueba.h"
#include "relay/puentes.h"
#include "relay/registro_relay.h"
#include "relay/servidores.h"
#include "relay/voz.h"
#include "server/proteccion.h"

namespace ventrik::relay {

constexpr std::size_t kMaximoEntrantes = 128;
constexpr std::size_t kEntrantesPorIp = 8;
constexpr int kAceptadasPorVuelta = 16;
constexpr int kDatagramasPorVuelta = 64;
constexpr std::size_t kPuentesEntreUdp = 32;
constexpr std::chrono::milliseconds kEsperaMaxima{500};
constexpr std::chrono::milliseconds kPausaSiFallaAceptar{1000};

class Relay {
 public:
  Relay(cifrado::IdentidadServidor& identidad, OpcionesRelay opciones, RegistroDelRelay& registro);
  ~Relay();
  Relay(const Relay&) = delete;
  Relay& operator=(const Relay&) = delete;

  bool escuchar();
  std::uint16_t puerto() const { return puerto_; }
  const cifrado::Huella& huella() const { return identidad_.huella(); }
  void correr(const std::atomic<bool>& seguir);
  void despertar() const { despertador_.despertar(); }
  std::size_t servidores_anotados() const { return anotados_; }

 private:
  struct Entrante {
    ~Entrante();
    red::Socket socket;
    red::Direccion origen;
    Instante limite{};
    JuntaDeSaludo saludo;
    std::optional<protocolo::ClaseDeSaludo> clase;
  };

  std::chrono::milliseconds armar(Listos& listos, Instante ahora);
  void armar_puentes(Listos& listos, Instante& plazo, Instante ahora);
  void atender_udp(const red::Socket& udp, Instante ahora);
  void aceptar_nuevas(const red::Socket& escucha, Instante ahora);
  void clasificar(Entrante& entrante, Instante ahora);
  void avanzar_consultas(const Listos& listos, Instante ahora);
  void avanzar_puentes(const Listos& listos, Instante ahora);
  void avanzar_pruebas(Instante ahora);
  void vencer(Instante ahora);
  void quitar_terminadas(Instante ahora);
  Contexto contexto();

  cifrado::IdentidadServidor& identidad_;
  OpcionesRelay opciones_;
  RegistroDelRelay& registro_;
  std::unique_ptr<cifrado::ConfigTls> config_;
  red::Socket escucha4_;
  red::Socket escucha6_;
  red::Socket udp4_;
  red::Socket udp6_;
  std::uint16_t puerto_ = 0;
  red::Despertador despertador_;
  servidor::Proteccion proteccion_;
  TablaDeServidores servidores_;
  Puentes puentes_;
  VozDelRelay voz_;
  Codigos codigos_;
  PruebasDePuerto pruebas_;
  CubetaDeBytes total_;
  std::map<red::ClaveDeIp, servidor::Cubeta> busquedas_;
  std::vector<std::unique_ptr<Consulta>> consultas_;
  std::vector<std::unique_ptr<Entrante>> entrantes_;
  std::vector<red::Subred> redes_;
  std::uint32_t proximo_id_ = 1;
  std::size_t ronda_ = 0;
  Instante aceptar_desde_{};
  std::atomic<std::size_t> anotados_{0};
};

}
