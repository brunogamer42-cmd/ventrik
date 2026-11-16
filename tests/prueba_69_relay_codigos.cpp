#include <cstdint>
#include <memory>
#include <vector>

#include "servidor_falso_relay.h"

#include "common/protocol/relay.h"
#include "relay_de_prueba.h"
#include <doctest/doctest.h>

namespace protocolo = ventrik::protocolo;

TEST_CASE("Arreglos 69 del relay: con mas servidores entran mas codigos cortos") {
  auto opciones = prueba::opciones_de_relay_de_prueba();
  opciones.servidores = 40;
  prueba::RelayDePrueba relay_de_prueba(opciones);
  const auto puerto = relay_de_prueba.puerto();
  std::vector<std::unique_ptr<prueba::ServidorFalso>> servidores;
  for (int i = 0; i < 33; ++i) {
    servidores.push_back(std::make_unique<prueba::ServidorFalso>(puerto, relay_de_prueba.huella()));
    REQUIRE(servidores.back()->anotarse());
    protocolo::RelayAnotarCodigo codigo;
    codigo.huella_lenta.fill(0x69);
    codigo.huella_lenta[0] = static_cast<std::uint8_t>(i);
    for (int j = 0; j < 63; ++j) {
      codigo.huella_lenta[1] = static_cast<std::uint8_t>(j);
      servidores.back()->canal().mandar(codigo);
    }
    codigo.huella_lenta[1] = 63;
    CHECK(servidores.back()->pedir(codigo));
  }
  prueba::CanalDeRelay programa(puerto, relay_de_prueba.huella());
  protocolo::RelayBuscarCodigo buscar;
  buscar.huella_lenta.fill(0x69);
  buscar.huella_lenta[0] = 32;
  buscar.huella_lenta[1] = 63;
  programa.mandar(buscar);
  const auto hallado = programa.esperar<protocolo::RelayCodigo>();
  REQUIRE(hallado);
  CHECK(hallado->huella_servidor == servidores.back()->huella().bytes());
}
