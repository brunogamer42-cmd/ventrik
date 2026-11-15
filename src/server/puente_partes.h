#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/huella.h"
#include "common/cifrado/identidad.h"
#include "common/protocol/caminos.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "server/proteccion.h"

namespace ventrik::servidor {
constexpr std::size_t kPuentesAMedioAbrir = 4;
constexpr std::size_t kSocketsDelPuente = 1 + kPuentesAMedioAbrir;
constexpr std::size_t kCodigosPorRelay = 100;
constexpr std::size_t kPersonasEnEspera = 64;
constexpr std::uint32_t kIntentosPorVuelta = 8192;
constexpr std::chrono::seconds kPingDelPuente{60};
constexpr std::chrono::seconds kAvisoDelPuente{25};
constexpr std::chrono::seconds kPlazoDelPuente{10};
constexpr std::chrono::seconds kEsperaMinimaDelPuente{2};
constexpr std::chrono::seconds kEsperaMaximaDelPuente{300};

using EnviarUdp = std::function<bool(const red::Direccion&, gsl::span<const std::uint8_t>)>;
using PuedeEntrar = std::function<bool(const red::Direccion&)>;

struct NuevaPorRelay {
  red::Socket socket;
  red::Direccion ip;
  protocolo::Pase32 pase{};
};

std::chrono::seconds espera_del_puente(std::uint32_t fallos, std::uint32_t azar);
std::optional<std::uint64_t> probar_tanda(const protocolo::RelayDesafio& desafio,
                                          const cifrado::Huella::Bytes& huella_servidor, std::uint64_t& siguiente,
                                          std::uint32_t intentos);
std::optional<protocolo::RelayAnotar> armar_anotar(const cifrado::IdentidadServidor& identidad,
                                                   const cifrado::Huella::Bytes& huella_relay,
                                                   const protocolo::RelayDesafio& desafio, std::uint64_t prueba);

class EleccionDeRelay {
 public:
  EleccionDeRelay() = default;
  ~EleccionDeRelay();
  EleccionDeRelay(const EleccionDeRelay&) = delete;
  EleccionDeRelay& operator=(const EleccionDeRelay&) = delete;
  void empezar(std::vector<protocolo::RelayConocido> relays, Instante ahora);
  std::optional<std::pair<std::vector<red::Direccion>, protocolo::RelayConocido>> siguiente(Instante ahora);
  void fallo(Instante ahora);
  void anda();
  Instante cuando() const { return cuando_; }
  void cerrar();

 private:
  struct Resolucion;
  std::vector<protocolo::RelayConocido> relays_;
  std::size_t actual_ = 0;
  std::uint32_t fallos_ = 0;
  Instante cuando_{};
  std::shared_ptr<Resolucion> resolucion_;
};
}
