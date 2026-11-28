#include <array>
#include <cstdint>

#include "common/protocol/relay.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;

TEST_CASE("ClaseDeSaludoComprobacionSoloElByteB4") {
  static_assert(kSaludoComprobacion == 0xB4);
  CHECK(clase_de_saludo(0xB4) == ClaseDeSaludo::comprobacion);
  CHECK(clase_de_saludo(0xB5) == ClaseDeSaludo::invalido);
  CHECK(clase_de_saludo(0xB0) == ClaseDeSaludo::invalido);
  CHECK(clase_de_saludo(0xB3) == ClaseDeSaludo::prueba);
  CHECK(clase_de_saludo(0x50) == ClaseDeSaludo::invalido);
  CHECK(clase_de_saludo(0x51) == ClaseDeSaludo::invalido);
  for (int byte = 0; byte < 256; ++byte) {
    const bool es_comprobacion = clase_de_saludo(static_cast<std::uint8_t>(byte)) == ClaseDeSaludo::comprobacion;
    CHECK(es_comprobacion == (byte == 0xB4));
  }
}

TEST_CASE("ClaseDeSaludoComprobacionNoSeArmaComoSaludoDe34") {
  SaludoBinario saludo;
  saludo.clase = ClaseDeSaludo::comprobacion;
  saludo.valor.fill(7);
  CHECK(armar_saludo(saludo) == std::array<std::uint8_t, kBytesSaludoBinario>{});
}
