#include <chrono>
#include <string>
#include <vector>

#include "client/invitacion.h"
#include "cliente_de_prueba.h"
#include "common/protocol/caminos.h"
#include "common/protocol/pedidos.h"
#include "relay_de_prueba.h"
#include "servidor_con_relay.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

namespace {
using namespace prueba;
using namespace std::chrono_literals;
namespace cliente = ventrik::cliente;
namespace protocolo = ventrik::protocolo;

protocolo::ReglasDeEnlace reglas_que_dejan_esta_pc() {
  protocolo::ReglasDeEnlace reglas;
  reglas.permitir_esta_pc = true;
  return reglas;
}

}

TEST_CASE("Invitacion con relay: el enlace leido trae el relay") {
  protocolo::EnlaceDeInvitacion enlace;
  enlace.secreto.fill(3);
  enlace.huella.fill(4);
  protocolo::RelayConocido relay;
  relay.nombre = "relay de prueba";
  relay.camino = protocolo::Camino{protocolo::TipoDeCamino::ipv4, {kLocal, 4567}, ""};
  relay.huella.fill(5);
  enlace.caminos.relay = relay;
  const auto leida = cliente::leer_invitacion(protocolo::armar_enlace(enlace), reglas_que_dejan_esta_pc());
  REQUIRE(leida.lectura == cliente::LecturaDeInvitacion::enlace);
  REQUIRE(leida.relay);
  CHECK(leida.relay->huella == relay.huella);
  CHECK(leida.relay->camino.direccion == relay.camino.direccion);
  CHECK(leida.direcciones.empty());

  protocolo::EnlaceDeInvitacion sin_relay;
  sin_relay.secreto.fill(3);
  sin_relay.huella.fill(4);
  sin_relay.caminos.directos.push_back(protocolo::Camino{protocolo::TipoDeCamino::ipv4, {kLocal, 4568}, ""});
  const auto directa = cliente::leer_invitacion(protocolo::armar_enlace(sin_relay), reglas_que_dejan_esta_pc());
  REQUIRE(directa.lectura == cliente::LecturaDeInvitacion::enlace);
  CHECK_FALSE(directa.relay);
  CHECK(directa.direcciones.size() == 1);
}

TEST_CASE("Invitacion con relay: con ocultar_ip el enlace no lleva la IP del servidor") {
  RelayDePrueba relay(opciones_del_relay());
  const auto archivo = base_con_relay(relay, true, L"ventrik_invitacion_relay_");
  const auto opciones = opciones_con_base(archivo);
  ServidorDePrueba servidor(opciones);
  REQUIRE(esperar_que([&] { return relay.el_relay().servidores_anotados() == 1; }, 15s));
  Cliente ana(servidor, "Ana", opciones.codigo_dueno);
  ana.entrar();
  ana.ordenar(protocolo::CrearInvitacion{});
  const auto creada = ana.esperar<protocolo::InvitacionCreada>({}, 15s);
  REQUIRE(creada);
  const std::vector<ventrik::red::Direccion> placas{servidor.direccion()};
  const auto texto = cliente::enlace_para_compartir(creada->secreto, servidor.huella().bytes(), creada->caminos, placas);
  const auto leida = cliente::leer_invitacion(texto, reglas_que_dejan_esta_pc());
  REQUIRE(leida.lectura == cliente::LecturaDeInvitacion::enlace);
  CHECK(leida.direcciones.empty());
  REQUIRE(leida.relay);
  CHECK(leida.relay->huella == relay.huella().bytes());
  CHECK(texto.find("127.0.0.1") == std::string::npos);
}

TEST_CASE("Invitacion con relay: direcciones_para_invitar reenvia a la de protocolo") {
  ventrik::red::Placa placa;
  ventrik::red::IpDePlaca ip;
  ip.red.direccion = ventrik::red::Direccion{0xC0A80105u, 0};
  ip.para_invitar = true;
  placa.ips.push_back(ip);
  placa.ips.push_back(ip);
  const std::vector<ventrik::red::Placa> placas{placa};
  CHECK(cliente::direcciones_para_invitar(placas, 4321) == protocolo::direcciones_para_invitar(placas, 4321));
  REQUIRE(cliente::direcciones_para_invitar(placas, 4321).size() == 1);
  CHECK(cliente::direcciones_para_invitar(placas, 4321)[0].puerto == 4321);
}
