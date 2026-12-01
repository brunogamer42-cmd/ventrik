#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "server/puente_consulta.h"
#include "common/cifrado/clave.h"
#include "common/protocol/directorio.h"
#include "common/protocol/marcos.h"
#include "common/protocol/relay.h"
#include "programa_falso_relay.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik::servidor;

namespace {
using std::chrono::milliseconds;
using std::chrono::seconds;

class RelayQueMide {
 public:
  RelayQueMide() : identidad_(prueba::identidad_nueva()), escucha_(ventrik::red::escuchar({prueba::kLocal, 0})) {
    REQUIRE(escucha_.valido());
    const auto donde = ventrik::red::direccion_local(escucha_);
    REQUIRE(donde);
    donde_ = *donde;
  }
  ventrik::protocolo::RelayConocido conocido() const {
    ventrik::protocolo::RelayConocido relay;
    relay.nombre = "R1";
    relay.camino.tipo = ventrik::protocolo::TipoDeCamino::ipv4;
    relay.camino.direccion = donde_;
    relay.huella = identidad_.huella().bytes();
    return relay;
  }
  const ventrik::red::Direccion& donde() const { return donde_; }
  std::vector<std::uint64_t> pings() const { return pings_; }
  void ping(std::uint64_t marca) {
    ventrik::protocolo::Ping mensaje;
    mensaje.marca = marca;
    mandar(mensaje);
  }
  void pong(std::uint64_t marca) {
    ventrik::protocolo::Pong mensaje;
    mensaje.marca = marca;
    mandar(mensaje);
  }
  void paso() {
    bool fallo = false;
    if (!punta_) {
      if (auto aceptado = ventrik::red::aceptar(escucha_, fallo)) {
        punta_ = std::make_unique<prueba::PuntaTls>(std::move(aceptado->first),
                                                    ventrik::cifrado::ConfigTls::para_servidor(identidad_));
      }
      return;
    }
    if (!saludado_ && punta_->apretar()) {
      saludado_ = true;
      ventrik::protocolo::RelayDesafio desafio;
      desafio.desafio.fill(7);
      mandar(desafio);
    }
    if (!saludado_) {
      return;
    }
    std::vector<std::uint8_t> llego;
    punta_->recibir(llego);
    gsl::span<const std::uint8_t> resto(llego);
    while (auto marco = ensamblador_.siguiente(resto)) {
      if (marco->tipo == static_cast<std::uint16_t>(ventrik::protocolo::TipoMensaje::relay_anotar)) {
        ventrik::protocolo::RelayAnotado anotado;
        anotado.tope_personas = 10;
        mandar(anotado);
        ventrik::protocolo::RelayTestigo testigo;
        testigo.testigo.fill(0x33);
        mandar(testigo);
      } else if (marco->tipo == static_cast<std::uint16_t>(ventrik::protocolo::TipoMensaje::ping)) {
        const auto ping = ventrik::protocolo::leer_mensaje<ventrik::protocolo::Ping>(
            gsl::span<const std::uint8_t>(marco->cuerpo));
        if (ping) {
          pings_.push_back(ping->marca);
        }
      }
    }
  }

 private:
  template <typename Mensaje>
  void mandar(const Mensaje& mensaje) {
    std::vector<std::uint8_t> bytes;
    REQUIRE(ventrik::protocolo::armar_mensaje(mensaje, bytes));
    std::size_t hecho = 0;
    CHECK(punta_->mandar(bytes, hecho));
  }

  ventrik::cifrado::IdentidadServidor identidad_;
  ventrik::red::Socket escucha_;
  ventrik::red::Direccion donde_;
  std::unique_ptr<prueba::PuntaTls> punta_;
  bool saludado_ = false;
  ventrik::protocolo::Ensamblador ensamblador_;
  std::vector<std::uint64_t> pings_;
};

struct Banco {
  RelayQueMide relay;
  ventrik::cifrado::IdentidadServidor servidor = prueba::identidad_nueva();
  std::unique_ptr<ventrik::cifrado::ConfigTls> config = ventrik::cifrado::ConfigTls::para_programa();
  ConsultaAlRelay consulta;
  Instante envio{};

  Banco() : consulta(relay.conocido(), {relay.donde()}, *config, servidor, std::chrono::steady_clock::now()) {}

  void bombear(const std::function<bool()>& listo, const std::function<Instante()>& ahora) {
    const auto limite = std::chrono::steady_clock::now() + seconds(15);
    while (!listo() && std::chrono::steady_clock::now() < limite) {
      consulta.atender(ahora());
      relay.paso();
      std::this_thread::sleep_for(milliseconds(1));
    }
  }

  void anotar() {
    bombear([&] { return consulta.fase() == ConsultaAlRelay::Fase::anotada; },
            [] { return std::chrono::steady_clock::now(); });
    REQUIRE(consulta.fase() == ConsultaAlRelay::Fase::anotada);
    REQUIRE(consulta.ms_al_relay() == ventrik::protocolo::kSinMedir);
  }

  void mandar_el_ping() {
    envio = std::chrono::steady_clock::now() + seconds(61);
    bombear([&] { return !relay.pings().empty(); }, [&] { return envio; });
    REQUIRE(relay.pings().size() == 1);
    CHECK(relay.pings()[0] == 1u);
  }

  void esperar(milliseconds cuanto, Instante ahora) {
    const auto hasta = std::chrono::steady_clock::now() + cuanto;
    bombear([&] { return std::chrono::steady_clock::now() >= hasta; }, [&] { return ahora; });
  }
};
}

TEST_CASE("PongConLaMarcaMideElRelay") {
  Banco banco;
  banco.anotar();
  banco.mandar_el_ping();
  banco.relay.pong(1);
  const Instante llegada = banco.envio + milliseconds(37);
  banco.bombear([&] { return banco.consulta.ms_al_relay() != ventrik::protocolo::kSinMedir; },
                [&] { return llegada; });
  CHECK(banco.consulta.ms_al_relay() == 37);
}

TEST_CASE("PongConOtraMarcaNoMide") {
  Banco banco;
  banco.anotar();
  banco.relay.pong(5);
  banco.esperar(milliseconds(100), std::chrono::steady_clock::now());
  CHECK(banco.consulta.ms_al_relay() == ventrik::protocolo::kSinMedir);
  banco.mandar_el_ping();
  const Instante llegada = banco.envio + milliseconds(12);
  banco.relay.pong(99);
  banco.esperar(milliseconds(100), llegada);
  CHECK(banco.consulta.ms_al_relay() == ventrik::protocolo::kSinMedir);
  banco.relay.pong(1);
  banco.bombear([&] { return banco.consulta.ms_al_relay() != ventrik::protocolo::kSinMedir; },
                [&] { return llegada; });
  CHECK(banco.consulta.ms_al_relay() == 12);
}

TEST_CASE("PingCadaMinutoAunqueHayaTrafico") {
  Banco banco;
  banco.anotar();
  const Instante base = std::chrono::steady_clock::now();
  banco.relay.ping(7);
  banco.esperar(milliseconds(100), base + seconds(30));
  CHECK(banco.relay.pings().empty());
  banco.relay.ping(8);
  banco.esperar(milliseconds(100), base + seconds(59));
  CHECK(banco.relay.pings().empty());
  banco.bombear([&] { return banco.relay.pings().size() == 1; }, [&] { return base + seconds(61); });
  REQUIRE(banco.relay.pings().size() == 1);
  banco.relay.ping(9);
  banco.esperar(milliseconds(100), base + seconds(90));
  CHECK(banco.relay.pings().size() == 1);
  banco.bombear([&] { return banco.relay.pings().size() == 2; }, [&] { return base + seconds(122); });
  REQUIRE(banco.relay.pings().size() == 2);
  CHECK(banco.relay.pings()[0] == 1u);
  CHECK(banco.relay.pings()[1] == 2u);
}

TEST_CASE("MsAlRelayMayorAlTopeQuedaSinMedir") {
  Banco banco;
  banco.anotar();
  banco.mandar_el_ping();
  banco.relay.pong(1);
  const Instante tarde = banco.envio + milliseconds(ventrik::protocolo::kMaximoMsAlRelay + 1);
  banco.esperar(milliseconds(100), tarde);
  CHECK(banco.consulta.ms_al_relay() == ventrik::protocolo::kSinMedir);
  banco.relay.pong(1);
  const Instante justo = banco.envio + milliseconds(ventrik::protocolo::kMaximoMsAlRelay);
  banco.bombear([&] { return banco.consulta.ms_al_relay() != ventrik::protocolo::kSinMedir; },
                [&] { return justo; });
  CHECK(banco.consulta.ms_al_relay() == ventrik::protocolo::kMaximoMsAlRelay);
}
