#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <windows.h>

#include "cliente_manual.h"
#include "common/cifrado/codigo_dueno.h"
#include "common/protocol/caminos.h"
#include "common/protocol/huella_lenta.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/relay.h"
#include "common/textos.h"
#include "relay_de_prueba.h"
#include "server/base.h"
#include "servidor_de_prueba.h"
#include "servidor_con_relay.h"
#include "servidor_falso_relay.h"
#include "voz_de_prueba.h"
#include <doctest/doctest.h>

using namespace prueba;
using namespace ventrik::protocolo;
using namespace std::chrono_literals;

namespace {

std::optional<RelayCodigo> buscar(CanalDeRelay& canal, const std::array<std::uint8_t, kBytesHuellaLenta>& huella) {
  canal.mandar(RelayBuscarCodigo{huella});
  auto codigo = canal.esperar<RelayCodigo>(2s);
  if (!codigo) {
    const auto negado = canal.esperar<RelayNegado>(2s);
    REQUIRE(negado);
    CHECK(negado->motivo == MotivoRelay::no_esta);
  }
  return codigo;
}

}

TEST_CASE("Servidor por relay: entra por el relay") {
  RelayDePrueba relay(opciones_del_relay());
  const auto archivo = base_con_relay(relay, false);
  const auto opciones = opciones_con_base(archivo);
  ServidorDePrueba servidor(opciones);
  REQUIRE(esperar_que([&] { return relay.el_relay().servidores_anotados() == 1; }, 15s));
  ClienteManual duena(servidor);
  REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
  ClienteManual beto(servidor, saludar_puente(relay.puerto(), servidor.huella()));
  REQUIRE(beto.presentarse("Beto"));
  duena.mandar(PedirConfigDeRed{});
  const auto config = duena.esperar<ConfigDeRedDelServidor>();
  REQUIRE(config);
  CHECK(config->estado.relay == EstadoRelay::anotado);
}

TEST_CASE("Servidor por relay: bloqueo por IP real") {
  RelayDePrueba relay(opciones_del_relay());
  const auto archivo = base_con_relay(relay, false);
  auto opciones = opciones_con_base(archivo);
  opciones.proteccion.fallas_para_bloquear = 1;
  opciones.tiempo_para_saludar = 1s;
  ServidorDePrueba servidor(opciones);
  REQUIRE(esperar_que([&] { return relay.el_relay().servidores_anotados() == 1; }, 15s));
  const ventrik::red::Direccion otra_ip{0x7F000002, 0};
  auto atacante = saludar_puente(relay.puerto(), servidor.huella(), &otra_ip);
  const std::array<std::uint8_t, 8> basura{1, 2, 3, 4, 5, 6, 7, 8};
  mandar_crudo(atacante, basura);
  const std::string cortada(
      ventrik::texto(ventrik::idioma_de_windows(), ventrik::Clave::relay_evento_cortada_por_el_servidor));
  CHECK(esperar_que([&] { return relay.registro_tiene(cortada); }, 10s));
  CHECK(cerrado_por_el_otro(atacante));
  ClienteManual beto(servidor, saludar_puente(relay.puerto(), servidor.huella()));
  CHECK(beto.presentarse("Beto"));
}

TEST_CASE("Servidor por relay: codigos anotados y ocultar ip") {
  RelayDePrueba relay(opciones_del_relay());
  const auto archivo = base_con_relay(relay, true);
  const auto opciones = opciones_con_base(archivo);
  ServidorDePrueba servidor(opciones);
  REQUIRE(esperar_que([&] { return relay.el_relay().servidores_anotados() == 1; }, 15s));
  ClienteManual duena(servidor);
  REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
  duena.mandar(CrearInvitacion{});
  const auto creada = duena.esperar<InvitacionCreada>(15s);
  REQUIRE(creada);
  CHECK(creada->caminos.directos.empty());
  REQUIRE(creada->caminos.relay);
  CHECK(creada->caminos.relay->huella == relay.huella().bytes());
  const auto lento = huella_lenta(creada->codigo);
  REQUIRE(lento);
  const auto* huella = &lento->busqueda;
  CanalDeRelay canal(relay.puerto(), relay.huella());
  std::optional<RelayCodigo> hallado;
  for (const auto hasta = Reloj::now() + 15s; !hallado && Reloj::now() < hasta;) {
    hallado = buscar(canal, *huella);
    if (!hallado) {
      std::this_thread::sleep_for(200ms);
    }
  }
  REQUIRE(hallado);
  CHECK(hallado->huella_servidor == servidor.huella().bytes());
  CHECK(prueba_lenta_valida(*lento, servidor.huella().bytes(), hallado->prueba));
  CHECK_FALSE(prueba_lenta_valida(*lento, relay.huella().bytes(), hallado->prueba));
  AnularInvitacion anular;
  anular.id = creada->id;
  duena.mandar(anular);
  bool borrado = false;
  for (const auto hasta = Reloj::now() + 15s; !borrado && Reloj::now() < hasta;) {
    borrado = !buscar(canal, *huella);
    if (!borrado) {
      std::this_thread::sleep_for(200ms);
    }
  }
  CHECK(borrado);
}

TEST_CASE("Servidor por relay: la voz que cambia de direccion por el relay sigue andando despues del eco") {
  RelayDePrueba relay(opciones_del_relay());
  const auto archivo = base_con_relay(relay, false);
  const auto opciones = opciones_con_base(archivo);
  ServidorDePrueba servidor(opciones);
  REQUIRE(esperar_que([&] { return relay.el_relay().servidores_anotados() == 1; }, 15s));
  ClienteManual duena(servidor);
  REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
  ClienteManual beto(servidor, saludar_puente(relay.puerto(), servidor.huella()));
  REQUIRE(beto.presentarse("Beto"));
  beto.mandar(EntrarACanal{ventrik::protocolo::kCanalGeneral});
  const auto clave = beto.esperar<ClaveVoz>();
  REQUIRE(clave);
  std::array<std::uint8_t, 32> psk{};
  REQUIRE(beto.exportar(clave->identidad, psk));
  const auto vieja = ventrik::red::abrir_udp(ventrik::red::Direccion{kLocal, 0});
  const auto nueva = ventrik::red::abrir_udp(ventrik::red::Direccion{0x7F000002, 0});
  REQUIRE(vieja.valido());
  REQUIRE(nueva.valido());
  const ventrik::red::Socket* actual = &vieja;
  voz_de_prueba::ClienteDeVoz voz(
      *clave, psk, ventrik::red::Direccion{kLocal, relay.puerto()},
      [&](const ventrik::red::Direccion& destino, gsl::span<const std::uint8_t> datos) {
        ventrik::red::enviar_a(*actual, destino, datos);
      });
  std::uint64_t marca = 0;
  const auto hasta_un_pong_despues_de = [&](std::uint64_t desde) {
    const auto limite = std::chrono::steady_clock::now() + 20s;
    auto proximo = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() < limite) {
      voz.avanzar();
      if (voz.listo && std::chrono::steady_clock::now() >= proximo) {
        voz.mandar(Ping{++marca});
        proximo = std::chrono::steady_clock::now() + 200ms;
      }
      std::array<std::uint8_t, kMaximoDatagrama> leido{};
      if (ventrik::red::esperar(*actual, true, false, 20ms) == ventrik::red::Espera::lista) {
        const auto recibido = ventrik::red::recibir_de(*actual, leido);
        if (recibido && recibido->largo > 0) {
          voz.llegar(recibido->origen, gsl::span<const std::uint8_t>(leido).first(recibido->largo));
        }
      }
      for (const auto pong : voz.pongs) {
        if (pong > desde) {
          return true;
        }
      }
    }
    return false;
  };
  REQUIRE(hasta_un_pong_despues_de(0));
  CHECK(voz.controles.empty());
  actual = &nueva;
  REQUIRE(hasta_un_pong_despues_de(marca));
  REQUIRE_FALSE(voz.controles.empty());
  CHECK(voz.controles.front().tipo == TipoDeControlUdp::ida_y_vuelta);
  CHECK(voz.ajenos == 0);
}
