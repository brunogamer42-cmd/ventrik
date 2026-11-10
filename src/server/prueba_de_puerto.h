#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

extern "C" {
#include <mbedtls/constant_time.h>
}

#include "common/cifrado/secreto.h"
#include "common/protocol/caminos.h"
#include "common/protocol/hostear.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "server/proteccion.h"

namespace ventrik::servidor {

constexpr std::chrono::seconds kDuracionPruebaDePuerto{protocolo::kSegundosProbarPuerto};
constexpr std::size_t kMaximoRespuestasPrueba = 8;

class PruebaDePuerto {
 public:
  PruebaDePuerto() = default;
  ~PruebaDePuerto();
  PruebaDePuerto(const PruebaDePuerto&) = delete;
  PruebaDePuerto& operator=(const PruebaDePuerto&) = delete;

  void esperar(const protocolo::NumeroDePrueba& numero, const std::vector<red::Direccion>& relays, Instante ahora);
  std::optional<std::array<std::uint8_t, protocolo::kBytesSaludoBinario>> atender_tcp(const protocolo::SaludoBinario& saludo, const red::Direccion& origen, Instante ahora);
  std::optional<std::vector<std::uint8_t>> atender_udp(const protocolo::ControlUdp& control, const red::Direccion& origen, Instante ahora);
  void revisar(Instante ahora);
  bool esperando() const { return hasta_.has_value(); }
  std::size_t respuestas() const { return respuestas_; }

 private:
  bool vale(const std::array<std::uint8_t, protocolo::kBytesValorDeSaludo>& valor, const red::Direccion& origen, Instante ahora);
  void olvidar();

  protocolo::NumeroDePrueba numero_{};
  std::vector<red::ClaveDeIp> relays_;
  std::optional<Instante> hasta_;
  std::size_t respuestas_ = 0;
};

inline void PruebaDePuerto::olvidar() {
  cifrado::borrar(numero_);
  relays_.clear();
  hasta_.reset();
  respuestas_ = 0;
}

inline PruebaDePuerto::~PruebaDePuerto() {
  olvidar();
}

inline void PruebaDePuerto::esperar(const protocolo::NumeroDePrueba& numero, const std::vector<red::Direccion>& relays,
                                    Instante ahora) {
  olvidar();
  if (relays.empty()) {
    return;
  }
  numero_ = numero;
  for (const red::Direccion& relay : relays) {
    const red::ClaveDeIp clave = red::clave_de_ip(relay);
    if (std::find(relays_.begin(), relays_.end(), clave) == relays_.end()) {
      relays_.push_back(clave);
    }
  }
  hasta_ = ahora + kDuracionPruebaDePuerto;
}

inline bool PruebaDePuerto::vale(const std::array<std::uint8_t, protocolo::kBytesValorDeSaludo>& valor,
                                 const red::Direccion& origen, Instante ahora) {
  if (!hasta_ || ahora >= *hasta_ || respuestas_ >= kMaximoRespuestasPrueba) {
    return false;
  }
  const red::ClaveDeIp clave = red::clave_de_ip(origen);
  if (std::find(relays_.begin(), relays_.end(), clave) == relays_.end()) {
    return false;
  }
  if (mbedtls_ct_memcmp(valor.data(), numero_.data(), numero_.size()) != 0) {
    return false;
  }
  ++respuestas_;
  return true;
}

inline std::optional<std::array<std::uint8_t, protocolo::kBytesSaludoBinario>> PruebaDePuerto::atender_tcp(
    const protocolo::SaludoBinario& saludo, const red::Direccion& origen, Instante ahora) {
  if (saludo.clase != protocolo::ClaseDeSaludo::prueba || !vale(saludo.valor, origen, ahora)) {
    return std::nullopt;
  }
  return protocolo::armar_saludo(saludo);
}

inline std::optional<std::vector<std::uint8_t>> PruebaDePuerto::atender_udp(const protocolo::ControlUdp& control,
                                                                             const red::Direccion& origen,
                                                                             Instante ahora) {
  if (control.tipo != protocolo::TipoDeControlUdp::prueba || !vale(control.valor, origen, ahora)) {
    return std::nullopt;
  }
  return protocolo::armar_control_udp(control);
}

inline void PruebaDePuerto::revisar(Instante ahora) {
  if (hasta_ && ahora >= *hasta_) {
    olvidar();
  }
}

int probar_puerto(const protocolo::PedidoProbarPuerto& pedido, const std::wstring& programa, const std::wstring& carpeta);

}
