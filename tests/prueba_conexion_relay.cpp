#include <winsock2.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

#include "client/conexion.h"
#include "client/sesion.h"
#include "cliente_de_prueba.h"
#include "common/protocol/relay.h"
#include "identidad_de_prueba.h"
#include "relay_de_prueba.h"
#include "servidor_con_relay.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

using namespace prueba;
using namespace std::chrono_literals;
namespace red = ventrik::red;
namespace cliente = ventrik::cliente;
using ventrik::cifrado::Huella;
using ventrik::protocolo::Camino;
using ventrik::protocolo::ClaseDeSaludo;
using ventrik::protocolo::TipoDeCamino;

namespace {

using Reloj = std::chrono::steady_clock;

std::vector<std::uint8_t> recibir_exacto(const red::Socket& socket, std::size_t cuantos, std::chrono::milliseconds plazo) {
  std::vector<std::uint8_t> datos;
  std::array<char, 64> parte{};
  for (const auto hasta = Reloj::now() + plazo; datos.size() < cuantos && Reloj::now() < hasta;) {
    if (red::esperar(socket, true, false, 20ms) != red::Espera::lista) {
      continue;
    }
    const int falta = static_cast<int>(std::min(parte.size(), cuantos - datos.size()));
    const int leido = recv(static_cast<SOCKET>(socket.get()), parte.data(), falta, 0);
    if (leido <= 0) {
      break;
    }
    datos.insert(datos.end(), parte.begin(), parte.begin() + leido);
  }
  return datos;
}

red::Socket aceptar_uno(const red::Socket& escucha, std::chrono::milliseconds plazo) {
  for (const auto hasta = Reloj::now() + plazo; Reloj::now() < hasta;) {
    if (red::esperar(escucha, true, false, 20ms) != red::Espera::lista) {
      continue;
    }
    bool fallo = false;
    if (auto aceptado = red::aceptar(escucha, fallo)) {
      return std::move(aceptado->first);
    }
  }
  return red::Socket{};
}

std::uint16_t puerto_cerrado() {
  const auto escucha = red::escuchar({kLocal, 0});
  REQUIRE(escucha.valido());
  const auto local = red::direccion_local(escucha);
  REQUIRE(local);
  return local->puerto;
}

bool mandar_todo(const red::Socket& socket, const char* datos, int largo) {
  for (int hecho = 0; hecho < largo;) {
    const int salio = send(static_cast<SOCKET>(socket.get()), datos + hecho, largo - hecho, 0);
    if (salio > 0) {
      hecho += salio;
    } else if (salio == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) {
      red::esperar(socket, false, true, 50ms);
    } else {
      return false;
    }
  }
  return true;
}

class RelayQueReenvia {
 public:
  explicit RelayQueReenvia(const red::Direccion& destino) : escucha_(red::escuchar({kLocal, 0})), destino_(destino) {
    REQUIRE(escucha_.valido());
    const auto local = red::direccion_local(escucha_);
    REQUIRE(local);
    puerto_ = local->puerto;
    hilo_ = std::thread([this] { correr(); });
  }
  ~RelayQueReenvia() {
    seguir_ = false;
    hilo_.join();
  }
  RelayQueReenvia(const RelayQueReenvia&) = delete;
  RelayQueReenvia& operator=(const RelayQueReenvia&) = delete;

  Camino camino() const { return Camino{TipoDeCamino::ipv4, {kLocal, puerto_}, ""}; }
  int aceptadas() const { return aceptadas_; }
  std::optional<ventrik::protocolo::SaludoBinario> saludo() {
    const std::lock_guard<std::mutex> candado(candado_);
    return saludo_;
  }

 private:
  void correr() {
    while (seguir_) {
      const auto entrada = aceptar_uno(escucha_, 50ms);
      if (!entrada.valido()) {
        continue;
      }
      ++aceptadas_;
      const auto leido = recibir_exacto(entrada, ventrik::protocolo::kBytesSaludoBinario, 3s);
      {
        const std::lock_guard<std::mutex> candado(candado_);
        saludo_ = ventrik::protocolo::leer_saludo(leido);
      }
      const auto salida = red::conectar(destino_, 2s);
      if (salida.valido()) {
        reenviar(entrada, salida);
      }
    }
  }

  void reenviar(const red::Socket& uno, const red::Socket& otro) {
    std::array<char, 16384> parte{};
    while (seguir_) {
      bool movio = false;
      for (const auto& par : {std::make_pair(&uno, &otro), std::make_pair(&otro, &uno)}) {
        if (red::esperar(*par.first, true, false, 0ms) != red::Espera::lista) {
          continue;
        }
        const int leido = recv(static_cast<SOCKET>(par.first->get()), parte.data(), static_cast<int>(parte.size()), 0);
        if (leido <= 0 || !mandar_todo(*par.second, parte.data(), leido)) {
          return;
        }
        movio = true;
      }
      if (!movio) {
        std::this_thread::sleep_for(2ms);
      }
    }
  }

  red::Socket escucha_;
  red::Direccion destino_;
  std::uint16_t puerto_ = 0;
  std::atomic<bool> seguir_{true};
  std::atomic<int> aceptadas_{0};
  std::mutex candado_;
  std::optional<ventrik::protocolo::SaludoBinario> saludo_;
  std::thread hilo_;
};

Huella huella_de_mentira() {
  Huella::Bytes bytes{};
  bytes.fill(0x5A);
  return Huella(bytes);
}

struct ConRelay {
  RelayDePrueba relay{opciones_del_relay()};
  std::wstring archivo = base_con_relay(relay, false, L"ventrik_conexion_relay_");
  ventrik::servidor::Opciones opciones = opciones_con_base(archivo);
  ServidorDePrueba servidor{opciones};
  ConRelay() { REQUIRE(esperar_que([&] { return relay.el_relay().servidores_anotados() == 1; }, 15s)); }
};

cliente::OpcionesConexion por_el_relay(const Camino& relay, bool sin_directos) {
  cliente::OpcionesConexion opciones;
  opciones.relay = relay;
  opciones.sin_directos = sin_directos;
  opciones.tiempo_para_conectar = 2s;
  return opciones;
}

cliente::OpcionesSesion sesion_por_el_relay(const Camino& relay, bool sin_directos) {
  cliente::OpcionesSesion opciones;
  opciones.conexion = por_el_relay(relay, sin_directos);
  return opciones;
}

}

TEST_CASE("Abrir por relay: manda el saludo de puente por IP y no usa un nombre que da esta PC") {
  const auto escucha = red::escuchar({kLocal, 0});
  REQUIRE(escucha.valido());
  const auto local = red::direccion_local(escucha);
  REQUIRE(local);
  const auto huella = huella_de_mentira();
  CHECK_FALSE(cliente::abrir_por_relay(Camino{TipoDeCamino::nombre, {0, local->puerto}, "localhost"}, huella, {})
                  .has_value());
  for (const auto& camino : {Camino{TipoDeCamino::ipv4, {kLocal, local->puerto}, ""}}) {
    const auto conectado = cliente::abrir_por_relay(camino, huella, {});
    REQUIRE(conectado);
    CHECK(conectado->destino.puerto == local->puerto);
    const auto entrada = aceptar_uno(escucha, 3s);
    REQUIRE(entrada.valido());
    const auto leido = recibir_exacto(entrada, ventrik::protocolo::kBytesSaludoBinario, 3s);
    CHECK(leido.size() == ventrik::protocolo::kBytesSaludoBinario);
    const auto saludo = ventrik::protocolo::leer_saludo(leido);
    REQUIRE(saludo);
    CHECK(saludo->clase == ClaseDeSaludo::puente);
    CHECK(saludo->valor == huella.bytes());
  }
}

TEST_CASE("Abrir por relay: sin respuesta") {
  cliente::OpcionesConexion opciones;
  opciones.tiempo_para_conectar = 1s;
  CHECK_FALSE(cliente::abrir_por_relay(Camino{TipoDeCamino::ipv4, {kLocal, puerto_cerrado()}, ""}, huella_de_mentira(), opciones));
}

TEST_CASE("Conexion por relay: sin directos entra solo por el relay") {
  ConRelay montaje;
  const auto resultado = cliente::conectar(montaje.servidor.direccion(), montaje.servidor.huella(), presentacion("Beto"),
                                           por_el_relay(camino_del_relay(montaje.relay), true));
  REQUIRE(resultado.estado == cliente::EstadoConexion::conectado);
  CHECK(resultado.por_relay);
  CHECK(resultado.destino == red::Direccion{kLocal, montaje.relay.puerto()});
  CHECK(resultado.presentado);
  CHECK(resultado.abierta);
}

TEST_CASE("Conexion por relay: directo que no contesta y entra por el relay") {
  ConRelay montaje;
  const auto resultado = cliente::conectar({kLocal, puerto_cerrado()}, montaje.servidor.huella(), presentacion("Beto"),
                                           por_el_relay(camino_del_relay(montaje.relay), false));
  REQUIRE(resultado.estado == cliente::EstadoConexion::conectado);
  CHECK(resultado.por_relay);
  CHECK(resultado.destino == red::Direccion{kLocal, montaje.relay.puerto()});
}

TEST_CASE("Conexion por relay: directo que anda no usa el relay") {
  ServidorDePrueba servidor;
  RelayQueReenvia relay(servidor.direccion());
  const auto resultado = cliente::conectar(servidor.direccion(), servidor.huella(), presentacion("Beto"),
                                           por_el_relay(relay.camino(), false));
  REQUIRE(resultado.estado == cliente::EstadoConexion::conectado);
  CHECK_FALSE(resultado.por_relay);
  CHECK(resultado.destino == servidor.direccion());
  CHECK(relay.aceptadas() == 0);
}

TEST_CASE("Conexion por relay: sin relay y directo cortado no entra") {
  const auto resultado = cliente::conectar({kLocal, puerto_cerrado()}, huella_de_mentira(), presentacion("Beto"));
  CHECK(resultado.estado == cliente::EstadoConexion::sin_respuesta);
  CHECK_FALSE(resultado.por_relay);
}

TEST_CASE("Conexion por relay: el TLS exige la huella del servidor") {
  ServidorDePrueba otro;
  RelayQueReenvia relay(otro.direccion());
  const auto pedida = huella_de_mentira();
  const auto resultado =
      cliente::conectar({kLocal, puerto_cerrado()}, pedida, presentacion("Beto"), por_el_relay(relay.camino(), true));
  CHECK(resultado.estado == cliente::EstadoConexion::huella_distinta);
  const auto saludo = relay.saludo();
  REQUIRE(saludo);
  CHECK(saludo->clase == ClaseDeSaludo::puente);
  CHECK(saludo->valor == pedida.bytes());
  CHECK(otro.cuantos(ventrik::servidor::Evento::presentada) == 0);
}

TEST_CASE("Conexion por relay: sesion con chat y voz por el relay") {
  ConRelay montaje;
  Cliente ana(montaje.servidor, "Ana", montaje.opciones.codigo_dueno);
  Cliente beto({kLocal, puerto_cerrado()}, montaje.servidor.huella(), "Beto", {},
               sesion_por_el_relay(camino_del_relay(montaje.relay), true));
  ana.entrar_con_voz();
  beto.entrar_con_voz();
  ana.ordenar(ventrik::protocolo::EnviarChat{ventrik::protocolo::kCanalGeneral, "hola"});
  const auto en_beto = beto.esperar<ventrik::protocolo::MensajeChat>();
  REQUIRE(en_beto);
  CHECK(en_beto->texto == "hola");
  beto.ordenar(ventrik::protocolo::EnviarChat{ventrik::protocolo::kCanalGeneral, "chau"});
  CHECK(ana.esperar<ventrik::protocolo::MensajeChat>(
      [](const ventrik::protocolo::MensajeChat& m) { return m.texto == "chau"; }));
  const auto puente_ana = std::make_shared<cliente::PuenteVoz>();
  const auto puente_beto = std::make_shared<cliente::PuenteVoz>();
  ana.voz(puente_ana);
  beto.voz(puente_beto);
  CHECK(llega_alguno(*puente_ana, *puente_beto));
  CHECK(llega_alguno(*puente_beto, *puente_ana));
}

TEST_CASE("Conexion por relay: sesion con el directo cortado entra por el relay") {
  ConRelay montaje;
  Cliente beto({kLocal, puerto_cerrado()}, montaje.servidor.huella(), "Beto", {},
               sesion_por_el_relay(camino_del_relay(montaje.relay), false));
  const auto intento = beto.esperar<cliente::IntentoDeConexion>();
  REQUIRE(intento);
  CHECK(intento->estado == cliente::EstadoConexion::conectado);
  CHECK(intento->destino == red::Direccion{kLocal, montaje.relay.puerto()});
}
