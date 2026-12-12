#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <thread>
#include <vector>

#include <gsl/gsl>

#include <doctest/doctest.h>

#include "client/ping_de_explorar.h"
#include "common/protocol/ping_publico.h"
#include "directorio_fichas_de_prueba.h"

namespace {

using ventrik::cliente::InstanteDeExplorar;
using ventrik::cliente::PingsDeExplorar;
using ventrik::cliente::TopeDeRelays;
using ventrik::protocolo::FichaPublica;
using ventrik::protocolo::RelayDeFicha;
using std::chrono::milliseconds;
using std::chrono::minutes;
using std::chrono::seconds;

constexpr std::uint32_t kLocal = 0x7F000001;

RelayDeFicha relay_numero(std::uint8_t numero, const char* direccion = "203.0.113.7:7703") {
  RelayDeFicha relay;
  relay.camino = caminos_de_prueba::camino_ip(direccion);
  relay.huella = caminos_de_prueba::huella_de(numero);
  return relay;
}

std::vector<RelayDeFicha> relays_distintos(std::size_t cuantos) {
  std::vector<RelayDeFicha> relays;
  for (std::size_t i = 0; i < cuantos; ++i) {
    relays.push_back(relay_numero(static_cast<std::uint8_t>(i + 1)));
  }
  return relays;
}

class EcoUdp {
 public:
  enum class Modo { eco, numero_cambiado, callado };

  explicit EcoUdp(Modo modo) : modo_(modo), socket_(ventrik::red::abrir_udp(ventrik::red::Direccion{kLocal, 0})) {
    REQUIRE(socket_.valido());
    const auto local = ventrik::red::direccion_local(socket_);
    REQUIRE(local.has_value());
    direccion_ = ventrik::red::Direccion{kLocal, local->puerto};
    hilo_ = std::thread([this] { correr(); });
  }
  ~EcoUdp() {
    seguir_ = false;
    hilo_.join();
  }
  EcoUdp(const EcoUdp&) = delete;
  EcoUdp& operator=(const EcoUdp&) = delete;

  const ventrik::red::Direccion& direccion() const { return direccion_; }
  int recibidos() const { return recibidos_; }

 private:
  void correr() {
    std::array<std::uint8_t, 128> datos{};
    while (seguir_) {
      if (ventrik::red::esperar(socket_, true, false, milliseconds(20)) != ventrik::red::Espera::lista) {
        continue;
      }
      const auto recibido = ventrik::red::recibir_de(socket_, datos);
      if (!recibido) {
        continue;
      }
      const auto numero = ventrik::protocolo::leer_ping_publico(gsl::span<const std::uint8_t>(datos.data(), recibido->largo));
      if (!numero) {
        continue;
      }
      ++recibidos_;
      if (modo_ == Modo::callado) {
        continue;
      }
      const auto pong = ventrik::protocolo::armar_pong_publico(modo_ == Modo::numero_cambiado ? *numero + 1 : *numero);
      ventrik::red::enviar_a(socket_, recibido->origen, pong);
    }
  }

  Modo modo_;
  ventrik::red::Socket socket_;
  ventrik::red::Direccion direccion_;
  std::atomic<bool> seguir_{true};
  std::atomic<int> recibidos_{0};
  std::thread hilo_;
};

}

TEST_CASE("TopeUnoCadaDoscientos") {
  TopeDeRelays tope;
  const auto relays = relays_distintos(3);
  const InstanteDeExplorar t0 = std::chrono::steady_clock::now();
  const auto primero = tope.siguiente(relays, t0);
  REQUIRE(primero.has_value());
  CHECK(primero->huella == relays[0].huella);
  CHECK_FALSE(tope.siguiente(relays, t0).has_value());
  CHECK_FALSE(tope.siguiente(relays, t0 + milliseconds(199)).has_value());
  const auto segundo = tope.siguiente(relays, t0 + milliseconds(200));
  REQUIRE(segundo.has_value());
  CHECK(segundo->huella == relays[1].huella);
  CHECK_FALSE(tope.siguiente(relays, t0 + milliseconds(300)).has_value());
  const auto tercero = tope.siguiente(relays, t0 + milliseconds(400));
  REQUIRE(tercero.has_value());
  CHECK(tercero->huella == relays[2].huella);
  CHECK_FALSE(tope.siguiente(relays, t0 + milliseconds(600)).has_value());
}

TEST_CASE("TopeUnoPorRelayCadaCincoMinutos") {
  TopeDeRelays tope;
  const auto relays = relays_distintos(1);
  const InstanteDeExplorar t0 = std::chrono::steady_clock::now();
  REQUIRE(tope.siguiente(relays, t0).has_value());
  CHECK_FALSE(tope.siguiente(relays, t0 + seconds(1)).has_value());
  CHECK_FALSE(tope.siguiente(relays, t0 + minutes(4)).has_value());
  CHECK_FALSE(tope.siguiente(relays, t0 + minutes(5)).has_value());
  CHECK(tope.siguiente(relays, t0 + minutes(5) + seconds(1)).has_value());
}

TEST_CASE("TopeDieciseisCadaCincoMinutos") {
  TopeDeRelays tope;
  const auto relays = relays_distintos(20);
  const InstanteDeExplorar t0 = std::chrono::steady_clock::now();
  std::size_t medidos = 0;
  for (std::size_t i = 0; i < 20; ++i) {
    if (tope.siguiente(relays, t0 + milliseconds(250) * static_cast<int>(i)).has_value()) {
      ++medidos;
    }
  }
  CHECK(medidos == 16);
  CHECK_FALSE(tope.siguiente(relays, t0 + seconds(10)).has_value());
  CHECK_FALSE(tope.siguiente(relays, t0 + minutes(4)).has_value());
  CHECK(tope.siguiente(relays, t0 + minutes(5) + seconds(10)).has_value());
}

TEST_CASE("TopeSoloVisibles") {
  TopeDeRelays tope;
  const InstanteDeExplorar t0 = std::chrono::steady_clock::now();
  const std::vector<RelayDeFicha> ninguno;
  CHECK_FALSE(tope.siguiente(ninguno, t0).has_value());
  const auto visibles = relays_distintos(2);
  const auto primero = tope.siguiente(visibles, t0);
  REQUIRE(primero.has_value());
  const std::vector<RelayDeFicha> uno = {visibles[1]};
  const auto otro = tope.siguiente(uno, t0 + milliseconds(300));
  REQUIRE(otro.has_value());
  CHECK(otro->huella == visibles[1].huella);
  CHECK_FALSE(tope.siguiente(uno, t0 + milliseconds(600)).has_value());
}

TEST_CASE("MismoRelayOtroCaminoSeMideAparte") {
  TopeDeRelays tope;
  const InstanteDeExplorar t0 = std::chrono::steady_clock::now();
  const std::vector<RelayDeFicha> visibles = {relay_numero(5, "203.0.113.7:7703"), relay_numero(5, "203.0.113.8:7703"),
                                              relay_numero(6, "203.0.113.7:7703")};
  CHECK(ventrik::cliente::clave_de_relay(visibles[0]) != ventrik::cliente::clave_de_relay(visibles[1]));
  CHECK(ventrik::cliente::clave_de_relay(visibles[0]) != ventrik::cliente::clave_de_relay(visibles[2]));
  CHECK(ventrik::cliente::clave_de_relay(visibles[0]) == ventrik::cliente::clave_de_relay(relay_numero(5)));
  CHECK(tope.siguiente(visibles, t0).has_value());
  CHECK(tope.siguiente(visibles, t0 + milliseconds(200)).has_value());
  CHECK(tope.siguiente(visibles, t0 + milliseconds(400)).has_value());
  CHECK_FALSE(tope.siguiente(visibles, t0 + milliseconds(600)).has_value());
}

TEST_CASE("ProximoSinVisiblesNoDespierta") {
  TopeDeRelays tope;
  const InstanteDeExplorar t0 = std::chrono::steady_clock::now();
  const std::vector<RelayDeFicha> ninguno;
  CHECK_FALSE(tope.proximo(ninguno, t0).has_value());
  const auto visibles = relays_distintos(2);
  REQUIRE(tope.siguiente(visibles, t0).has_value());
  const auto cuando = tope.proximo(visibles, t0 + milliseconds(50));
  REQUIRE(cuando.has_value());
  CHECK(*cuando == t0 + milliseconds(200));
  REQUIRE(tope.siguiente(visibles, t0 + milliseconds(200)).has_value());
  CHECK_FALSE(tope.proximo(visibles, t0 + milliseconds(250)).has_value());
  CHECK_FALSE(tope.proximo(ninguno, t0 + milliseconds(250)).has_value());
}

TEST_CASE("PingPorRelaySumaMsAlRelay") {
  FichaPublica ficha = directorio_de_prueba::publica_por_relay();
  ficha.ms_al_relay = 42;
  PingsDeExplorar pings;
  pings.relays[ventrik::cliente::clave_de_relay(*ficha.relay)] = 30;
  CHECK(ventrik::cliente::ping_de(ficha, pings) == 72);
  ficha.ms_al_relay = 60000;
  pings.relays[ventrik::cliente::clave_de_relay(*ficha.relay)] = 60000;
  CHECK(ventrik::cliente::ping_de(ficha, pings) == 0xFFFE);
}

TEST_CASE("PingPorRelaySinMsAlRelayEsGuion") {
  FichaPublica ficha = directorio_de_prueba::publica_por_relay();
  PingsDeExplorar pings;
  CHECK(ventrik::cliente::ping_de(ficha, pings) == ventrik::protocolo::kSinMedir);
  pings.relays[ventrik::cliente::clave_de_relay(*ficha.relay)] = 30;
  ficha.ms_al_relay = ventrik::protocolo::kSinMedir;
  CHECK(ventrik::cliente::ping_de(ficha, pings) == ventrik::protocolo::kSinMedir);
}

TEST_CASE("PingDirectoSinMedirEsGuion") {
  const FichaPublica ficha = directorio_de_prueba::publica_directa();
  PingsDeExplorar pings;
  CHECK(ventrik::cliente::ping_de(ficha, pings) == ventrik::protocolo::kSinMedir);
  pings.directos[ficha.huella] = 33;
  CHECK(ventrik::cliente::ping_de(ficha, pings) == 33);
  pings.directos.clear();
  pings.directos[caminos_de_prueba::huella_de(99)] = 10;
  CHECK(ventrik::cliente::ping_de(ficha, pings) == ventrik::protocolo::kSinMedir);
}

TEST_CASE("MideContraUnEcoLocal") {
  EcoUdp eco(EcoUdp::Modo::eco);
  const auto ms = ventrik::cliente::medir_directo(eco.direccion(), nullptr);
  REQUIRE(ms.has_value());
  CHECK(*ms >= 1);
  CHECK(*ms < 0xFFFF);
  CHECK(eco.recibidos() >= 1);
  CHECK(eco.recibidos() <= ventrik::cliente::kPingsDirectos);
}

TEST_CASE("PongConOtroNumeroNoCuenta") {
  EcoUdp eco(EcoUdp::Modo::numero_cambiado);
  CHECK_FALSE(ventrik::cliente::medir_directo(eco.direccion(), nullptr).has_value());
  CHECK(eco.recibidos() >= 1);
}

TEST_CASE("SinRespuestaDaNada") {
  EcoUdp eco(EcoUdp::Modo::callado);
  const auto antes = std::chrono::steady_clock::now();
  CHECK_FALSE(ventrik::cliente::medir_directo(eco.direccion(), nullptr).has_value());
  CHECK(std::chrono::steady_clock::now() - antes < seconds(5));
  CHECK(eco.recibidos() <= ventrik::cliente::kPingsDirectos);
}

TEST_CASE("CancelarCortaLaEspera") {
  EcoUdp eco(EcoUdp::Modo::callado);
  ventrik::red::Despertador cancelar;
  REQUIRE(cancelar.ok());
  std::thread despertar([&] {
    std::this_thread::sleep_for(milliseconds(100));
    cancelar.despertar();
  });
  const auto antes = std::chrono::steady_clock::now();
  CHECK_FALSE(ventrik::cliente::medir_directo(eco.direccion(), &cancelar.socket()).has_value());
  CHECK(std::chrono::steady_clock::now() - antes < seconds(1));
  despertar.join();
}
