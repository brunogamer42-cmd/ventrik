#include <chrono>
#include <cstdint>
#include <vector>

#include <gsl/gsl>

#include "caminos_de_prueba.h"
#include "common/cifrado/clave.h"
#include "common/protocol/directorio.h"
#include "server/puente_relay.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik::servidor;

TEST_CASE("SinAnotarNoHayMedida") {
  PuenteRelay puente;
  CHECK(puente.ms_al_relay() == ventrik::protocolo::kSinMedir);
  const auto servidor = prueba::identidad_nueva();
  const EnviarUdp enviar = [](const ventrik::red::Direccion&, gsl::span<const std::uint8_t>) { return true; };
  ventrik::protocolo::ConfigDeRed config;
  config.usar_relay = true;
  ventrik::protocolo::RelayConocido relay;
  relay.nombre = "Caido";
  relay.camino.tipo = ventrik::protocolo::TipoDeCamino::ipv4;
  relay.camino.direccion = caminos_de_prueba::ip("127.0.0.1:7791");
  relay.huella = caminos_de_prueba::huella_de(3);
  config.relays = {relay};
  REQUIRE(puente.iniciar(config, servidor, enviar, std::chrono::steady_clock::now()));
  CHECK(puente.estado() != ventrik::protocolo::EstadoRelay::anotado);
  CHECK(puente.ms_al_relay() == ventrik::protocolo::kSinMedir);
  puente.cerrar();
  CHECK(puente.ms_al_relay() == ventrik::protocolo::kSinMedir);
}
