#include <optional>

#include "cliente_de_prueba.h"
#include "common/cifrado/codigo_dueno.h"
#include "common/protocol/pedidos.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

using namespace prueba;
using namespace ventrik::protocolo;

TEST_CASE("Sesión y red: las órdenes de red llegan al servidor y a quien no manda se le niegan") {
  ventrik::servidor::Opciones opciones;
  opciones.codigo_dueno = ventrik::cifrado::CodigoDueno::generar();
  ServidorDePrueba servidor(opciones);
  Cliente beto(servidor, "Beto");
  beto.entrar();
  ventrik::cliente::Orden pedir = PedirConfigDeRed{};
  beto.ordenar(pedir);
  CHECK(beto.esperar<Negado>([](const Negado& n) {
    return n.pedido == TipoMensaje::pedir_config_de_red && n.motivo == MotivoNegado::sin_permiso;
  }));
  beto.ordenar(CambiarConfigDeRed{ConfigDeRed{}});
  CHECK(beto.esperar<Negado>([](const Negado& n) {
    return n.pedido == TipoMensaje::cambiar_config_de_red && n.motivo == MotivoNegado::sin_permiso;
  }));
  EsperarPruebaDePuerto espera;
  espera.numero.fill(9);
  beto.ordenar(espera);
  CHECK(beto.esperar<Negado>([](const Negado& n) {
    return n.pedido == TipoMensaje::esperar_prueba_de_puerto && n.motivo == MotivoNegado::sin_permiso;
  }));
}

TEST_CASE("Sesión y red: el dueño pide la red, la cambia y recibe la nueva") {
  ventrik::servidor::Opciones opciones;
  opciones.codigo_dueno = ventrik::cifrado::CodigoDueno::generar();
  ServidorDePrueba servidor(opciones);
  Cliente ana(servidor, "Ana", opciones.codigo_dueno);
  ana.entrar();
  ana.ordenar(PedirConfigDeRed{});
  const auto config = ana.esperar<ConfigDeRedDelServidor>();
  REQUIRE(config);
  CHECK(config->config.aparecer_en_red_local);
  CHECK_FALSE(config->config.solo_con_invitacion);
  ConfigDeRed nueva;
  nueva.solo_con_invitacion = true;
  ana.ordenar(CambiarConfigDeRed{nueva});
  CHECK(ana.esperar<ConfigDeRedDelServidor>([](const ConfigDeRedDelServidor& c) { return c.config.solo_con_invitacion; }));
  EsperarPruebaDePuerto espera;
  espera.numero.fill(9);
  ana.ordenar(espera);
  CHECK(ana.no_llega<Negado>());
}
