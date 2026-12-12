#include <winsock2.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#include "client/ping_de_explorar.h"
#include "common/cifrado/tls.h"
#include "common/protocol/marcos.h"
#include "common/protocol/mensajes.h"
#include "common/protocol/pedidos.h"
#include "directorio_vuelta_de_prueba.h"
#include "programa_falso_relay.h"
#include <doctest/doctest.h>

namespace {

using ventrik::protocolo::Marco;
using ventrik::protocolo::RelayDeFicha;
using ventrik::protocolo::TipoMensaje;
using std::chrono::milliseconds;
using std::chrono::seconds;

class ServidorDePingFalso {
 public:
  enum class Modo { contesta, rechaza, bienvenida_mala, pong_antes };

  explicit ServidorDePingFalso(Modo modo)
      : modo_(modo), identidad_(prueba::identidad_nueva()), escucha_(ventrik::red::escuchar({prueba::kLocal, 0})) {
    REQUIRE(escucha_.valido());
    const auto donde = ventrik::red::direccion_local(escucha_);
    REQUIRE(donde);
    donde_ = *donde;
    hilo_ = std::thread([this] { correr(); });
  }
  ~ServidorDePingFalso() {
    seguir_ = false;
    hilo_.join();
  }
  ServidorDePingFalso(const ServidorDePingFalso&) = delete;
  ServidorDePingFalso& operator=(const ServidorDePingFalso&) = delete;

  RelayDeFicha relay(bool huella_buena = true) const {
    RelayDeFicha relay;
    relay.camino.tipo = ventrik::protocolo::TipoDeCamino::ipv4;
    relay.camino.direccion = donde_;
    relay.huella = identidad_.huella().bytes();
    if (!huella_buena) {
      relay.huella[0] = static_cast<std::uint8_t>(relay.huella[0] ^ 0xFF);
    }
    return relay;
  }

  std::vector<std::uint16_t> tipos() const {
    std::lock_guard<std::mutex> candado(candado_);
    return tipos_;
  }

 private:
  void correr() {
    while (seguir_) {
      paso();
      std::this_thread::sleep_for(milliseconds(1));
    }
  }

  void paso() {
    if (!punta_) {
      bool fallo = false;
      if (auto aceptado = ventrik::red::aceptar(escucha_, fallo)) {
        punta_ = std::make_unique<prueba::PuntaTls>(std::move(aceptado->first),
                                                    ventrik::cifrado::ConfigTls::para_servidor(identidad_));
      }
      return;
    }
    if (!punta_->apretar()) {
      return;
    }
    std::vector<std::uint8_t> llego;
    punta_->recibir(llego);
    gsl::span<const std::uint8_t> resto(llego);
    while (auto marco = ensamblador_.siguiente(resto)) {
      {
        std::lock_guard<std::mutex> candado(candado_);
        tipos_.push_back(marco->tipo);
      }
      atender(*marco);
    }
  }

  void atender(const Marco& marco) {
    const auto tipo = static_cast<TipoMensaje>(marco.tipo);
    if (tipo == TipoMensaje::hola) {
      if (modo_ == Modo::rechaza) {
        ventrik::protocolo::Rechazo rechazo;
        rechazo.motivo = ventrik::protocolo::MotivoRechazo::servidor_viejo;
        ventrik::protocolo::Escritor escritor;
        ventrik::protocolo::escribir(escritor, rechazo);
        mandar_crudo(TipoMensaje::rechazo, escritor.datos());
        return;
      }
      ventrik::protocolo::Bienvenida bienvenida;
      bienvenida.protocolo = modo_ == Modo::bienvenida_mala ? ventrik::protocolo::kProtocoloMinimoDelDirectorio + 1
                                                            : ventrik::protocolo::kProtocoloMinimoDelDirectorio;
      ventrik::protocolo::Escritor escritor;
      ventrik::protocolo::escribir(escritor, bienvenida);
      mandar_crudo(TipoMensaje::bienvenida, escritor.datos());
      if (modo_ == Modo::pong_antes) {
        ventrik::protocolo::Pong pong;
        pong.marca = 1;
        mandar(pong);
      }
      return;
    }
    if (tipo == TipoMensaje::ping && modo_ == Modo::contesta) {
      const auto ping = ventrik::protocolo::leer_mensaje<ventrik::protocolo::Ping>(gsl::span<const std::uint8_t>(marco.cuerpo));
      if (ping) {
        ventrik::protocolo::Pong pong;
        pong.marca = ping->marca;
        mandar(pong);
      }
    }
  }

  void mandar_crudo(TipoMensaje tipo, const std::vector<std::uint8_t>& cuerpo) {
    std::vector<std::uint8_t> bytes;
    if (!ventrik::protocolo::armar_marco(static_cast<std::uint16_t>(tipo), cuerpo, bytes)) {
      return;
    }
    std::size_t hecho = 0;
    punta_->mandar(bytes, hecho);
  }

  template <typename Mensaje>
  void mandar(const Mensaje& mensaje) {
    std::vector<std::uint8_t> bytes;
    if (!ventrik::protocolo::armar_mensaje(mensaje, bytes)) {
      return;
    }
    std::size_t hecho = 0;
    punta_->mandar(bytes, hecho);
  }

  Modo modo_;
  ventrik::cifrado::IdentidadServidor identidad_;
  ventrik::red::Socket escucha_;
  ventrik::red::Direccion donde_;
  std::unique_ptr<prueba::PuntaTls> punta_;
  ventrik::protocolo::Ensamblador ensamblador_;
  mutable std::mutex candado_;
  std::vector<std::uint16_t> tipos_;
  std::atomic<bool> seguir_{true};
  std::thread hilo_;
};

}

TEST_CASE("BienvenidaAntesDelPongMide") {
  ServidorDePingFalso servidor(ServidorDePingFalso::Modo::contesta);
  const auto ms = ventrik::cliente::medir_relay(servidor.relay(), nullptr);
  REQUIRE(ms.has_value());
  CHECK(*ms < 0xFFFF);
  const auto tipos = servidor.tipos();
  REQUIRE(tipos.size() == 2);
  CHECK(tipos[0] == static_cast<std::uint16_t>(TipoMensaje::hola));
  CHECK(tipos[1] == static_cast<std::uint16_t>(TipoMensaje::ping));
}

TEST_CASE("MideContraUnaConsultaQueContestaPing") {
  vuelta_de_prueba::Montaje montaje;
  vuelta_de_prueba::Bombeo<false> bombeo(montaje.directorio);
  RelayDeFicha relay;
  const std::string texto = "127.0.0.1:" + std::to_string(montaje.directorio.puerto());
  relay.camino = caminos_de_prueba::camino_ip(texto.c_str());
  relay.huella = montaje.directorio.huella().bytes();
  const auto ms = ventrik::cliente::medir_relay(relay, nullptr);
  REQUIRE(ms.has_value());
  CHECK(*ms < 0xFFFF);
}

TEST_CASE("RechazoNoMide") {
  ServidorDePingFalso rechaza(ServidorDePingFalso::Modo::rechaza);
  CHECK_FALSE(ventrik::cliente::medir_relay(rechaza.relay(), nullptr).has_value());
  for (const auto tipo : rechaza.tipos()) {
    CHECK(tipo != static_cast<std::uint16_t>(TipoMensaje::ping));
  }
  ServidorDePingFalso mala(ServidorDePingFalso::Modo::bienvenida_mala);
  CHECK_FALSE(ventrik::cliente::medir_relay(mala.relay(), nullptr).has_value());
  for (const auto tipo : mala.tipos()) {
    CHECK(tipo != static_cast<std::uint16_t>(TipoMensaje::ping));
  }
  ServidorDePingFalso pong_antes(ServidorDePingFalso::Modo::pong_antes);
  CHECK_FALSE(ventrik::cliente::medir_relay(pong_antes.relay(), nullptr).has_value());
}

TEST_CASE("HuellaDistintaNoMide") {
  ServidorDePingFalso servidor(ServidorDePingFalso::Modo::contesta);
  CHECK_FALSE(ventrik::cliente::medir_relay(servidor.relay(false), nullptr).has_value());
  CHECK(servidor.tipos().empty());
}

TEST_CASE("CaminoPorNombreNoSeMide") {
  RelayDeFicha relay;
  relay.camino = caminos_de_prueba::camino_nombre("relay.ventrik.example", 7703);
  relay.huella = caminos_de_prueba::huella_de(7);
  const auto antes = std::chrono::steady_clock::now();
  CHECK_FALSE(ventrik::cliente::medir_relay(relay, nullptr).has_value());
  CHECK(std::chrono::steady_clock::now() - antes < seconds(1));
}

TEST_CASE("ApagadoDaNada") {
  RelayDeFicha relay;
  {
    ServidorDePingFalso servidor(ServidorDePingFalso::Modo::contesta);
    relay = servidor.relay();
  }
  CHECK_FALSE(ventrik::cliente::medir_relay(relay, nullptr).has_value());
}
