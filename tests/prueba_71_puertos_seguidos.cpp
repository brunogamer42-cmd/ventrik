#include <cstdint>
#include <vector>

#include "common/red/red.h"
#include "relay_de_prueba.h"
#include "servidor_externo.h"
#include <doctest/doctest.h>

namespace {

std::vector<ventrik::red::Socket> ocupar_udp_siguientes(int cuantos) {
  const auto escucha = ventrik::red::escuchar({prueba::kLocal, 0});
  const auto donde = ventrik::red::direccion_local(escucha);
  REQUIRE(donde);
  std::vector<ventrik::red::Socket> ocupados;
  for (int paso = 1; paso <= cuantos && donde->puerto + paso <= 65535; ++paso) {
    ocupados.push_back(ventrik::red::abrir_udp({prueba::kLocal, static_cast<std::uint16_t>(donde->puerto + paso)}));
  }
  return ocupados;
}

}

TEST_CASE("Puertos71: con UDP ocupado en los puertos que siguen, el relay igual abre TCP y UDP juntos") {
  const auto ocupados = ocupar_udp_siguientes(150);
  prueba::RelayDePrueba relay;
  CHECK(relay.puerto() != 0);
}

TEST_CASE("Puertos71: con UDP ocupado en los puertos que siguen, puerto_libre igual da uno con TCP y UDP") {
  const auto ocupados = ocupar_udp_siguientes(150);
  CHECK(prueba::puerto_libre() != 0);
}
