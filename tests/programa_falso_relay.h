#pragma once

#include <winsock2.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <thread>
#include <vector>

#include "common/cifrado/tls.h"
#include "common/protocol/marcos.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/relay.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

namespace prueba {

using Reloj = std::chrono::steady_clock;

inline bool sigue(ventrik::cifrado::Paso paso) { return paso != ventrik::cifrado::Paso::cerrado && paso != ventrik::cifrado::Paso::error; }

class PuntaTls {
 public:
  PuntaTls(ventrik::red::Socket socket, std::unique_ptr<ventrik::cifrado::ConfigTls> config)
      : socket_(std::move(socket)), config_(std::move(config)) {
    if (socket_.valido() && config_) tls_ = std::make_unique<ventrik::cifrado::SesionTls>(*config_, socket_.get());
  }
  bool valida() const { return tls_ != nullptr; }
  bool viva() const { return viva_; }
  ventrik::cifrado::SesionTls& tls() { return *tls_; }
  const ventrik::red::Socket& socket() const { return socket_; }
  bool apretar() {
    if (!listo_ && viva_) {
      const auto paso = tls_->apreton();
      listo_ = paso == ventrik::cifrado::Paso::listo;
      viva_ = sigue(paso);
    }
    return listo_;
  }
  bool mandar(gsl::span<const std::uint8_t> datos, std::size_t& hecho) {
    for (std::size_t escritos = 1; hecho < datos.size() && viva_ && escritos > 0; hecho += escritos) {
      escritos = 0;
      viva_ = sigue(tls_->escribir(datos.subspan(hecho), escritos));
    }
    return viva_;
  }
  bool recibir(std::vector<std::uint8_t>& destino) {
    std::array<std::uint8_t, 16384> parte{};
    for (auto paso = ventrik::cifrado::Paso::listo; paso == ventrik::cifrado::Paso::listo && viva_;) {
      std::size_t leidos = 0;
      paso = tls_->leer(parte, leidos);
      viva_ = sigue(paso);
      destino.insert(destino.end(), parte.begin(), parte.begin() + static_cast<std::ptrdiff_t>(leidos));
    }
    return viva_;
  }

 private:
  ventrik::red::Socket socket_;
  std::unique_ptr<ventrik::cifrado::ConfigTls> config_;
  std::unique_ptr<ventrik::cifrado::SesionTls> tls_;
  bool listo_ = false;
  bool viva_ = true;
};

inline bool apretar_las_dos(PuntaTls& a, PuntaTls& b) {
  for (const auto hasta = Reloj::now() + std::chrono::seconds(5); Reloj::now() < hasta && a.viva() && b.viva();) {
    const bool listo_a = a.apretar();
    if (b.apretar() && listo_a) return true;
    std::this_thread::yield();
  }
  return false;
}

inline std::vector<std::uint8_t> pasar(PuntaTls& desde, PuntaTls& hacia, const std::vector<std::uint8_t>& datos,
                                       bool devolver, std::chrono::milliseconds plazo = std::chrono::seconds(5)) {
  std::vector<std::uint8_t> llego;
  std::vector<std::uint8_t> vuelta;
  std::size_t ida = 0;
  std::size_t eco = 0;
  for (const auto hasta = Reloj::now() + plazo; Reloj::now() < hasta && (devolver ? vuelta : llego).size() < datos.size();) {
    if (!desde.mandar(datos, ida) || !hacia.recibir(llego)) break;
    if (devolver && (!hacia.mandar(llego, eco) || !desde.recibir(vuelta))) break;
    std::this_thread::yield();
  }
  return devolver ? vuelta : llego;
}

inline bool mandar_crudo(const ventrik::red::Socket& socket, gsl::span<const std::uint8_t> datos) {
  return send(static_cast<SOCKET>(socket.get()), reinterpret_cast<const char*>(datos.data()), static_cast<int>(datos.size()), 0) ==
         static_cast<int>(datos.size());
}

inline bool cerrado_por_el_otro(const ventrik::red::Socket& socket, std::chrono::milliseconds plazo = std::chrono::seconds(3)) {
  std::array<char, 4096> basura{};
  for (const auto hasta = Reloj::now() + plazo; Reloj::now() < hasta;) {
    if (ventrik::red::esperar(socket, true, false, std::chrono::milliseconds(20)) != ventrik::red::Espera::lista) continue;
    const int leido = recv(static_cast<SOCKET>(socket.get()), basura.data(), static_cast<int>(basura.size()), 0);
    if (leido == 0 || (leido < 0 && WSAGetLastError() != WSAEWOULDBLOCK)) return true;
  }
  return false;
}

inline std::optional<std::vector<std::uint8_t>> recibir_udp(const ventrik::red::Socket& socket,
                                                           std::chrono::milliseconds plazo = std::chrono::seconds(1)) {
  std::array<std::uint8_t, 2048> parte{};
  for (const auto hasta = Reloj::now() + plazo; Reloj::now() < hasta;) {
    if (const auto llego = ventrik::red::recibir_de(socket, parte)) {
      return std::vector<std::uint8_t>(parte.begin(), parte.begin() + static_cast<std::ptrdiff_t>(llego->largo));
    }
    ventrik::red::esperar(socket, true, false, std::chrono::milliseconds(10));
  }
  return std::nullopt;
}

inline std::vector<std::uint8_t> voz_con_numero(std::uint64_t numero, std::uint8_t relleno, bool como_dtls = true) {
  constexpr std::array<std::uint8_t, 13> kCabeza{23, 0xFE, 0xFD, 0, 0, 0, 0, 0, 0, 0, 0, 0, 40};
  std::vector<std::uint8_t> resto(53, relleno);
  if (como_dtls) std::copy(kCabeza.begin(), kCabeza.end(), resto.begin());
  std::vector<std::uint8_t> salida;
  REQUIRE(ventrik::protocolo::poner_numero(numero, resto, salida));
  return salida;
}

inline ventrik::red::Socket saludar_puente(std::uint16_t puerto, const ventrik::cifrado::Huella& huella,
                                           const ventrik::red::Direccion* origen = nullptr) {
  auto socket = ventrik::red::conectar({kLocal, puerto}, std::chrono::milliseconds(2000), nullptr, origen);
  REQUIRE(socket.valido());
  REQUIRE(mandar_crudo(socket, ventrik::protocolo::armar_saludo({ventrik::protocolo::ClaseDeSaludo::puente, huella.bytes()})));
  return socket;
}

inline std::unique_ptr<PuntaTls> punta_de_programa(ventrik::red::Socket socket, const ventrik::cifrado::Huella& huella) {
  auto punta = std::make_unique<PuntaTls>(std::move(socket), ventrik::cifrado::ConfigTls::para_programa());
  REQUIRE(punta->valida());
  punta->tls().exigir_huella(huella);
  return punta;
}

}
