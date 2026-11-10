#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>

#include "common/red/red.h"

namespace {

void exigir(bool condicion) {
  if (!condicion) {
    std::abort();
  }
}

void revisar_direccion(std::string_view texto) {
  const auto leida = ventrik::red::leer_direccion(texto);
  if (!leida) {
    return;
  }
  const std::string escrita = ventrik::red::a_texto(*leida);
  const auto otra_vez = ventrik::red::leer_direccion(escrita);
  exigir(otra_vez.has_value());
  exigir(ventrik::red::normalizada(*otra_vez) == ventrik::red::normalizada(*leida));
  exigir(ventrik::red::a_texto(*otra_vez) == escrita);
  exigir(ventrik::red::misma_ip(*leida, ventrik::red::normalizada(*leida)));
  exigir(ventrik::red::clave_de_ip(*leida) == ventrik::red::clave_de_ip(ventrik::red::normalizada(*leida)));
  const auto propia = ventrik::red::normalizada(*leida);
  const std::uint8_t entera = propia.familia == ventrik::red::Familia::ipv6 ? 128 : 32;
  exigir(ventrik::red::en_la_subred(propia, ventrik::red::Subred{propia, entera}));
}

void revisar_ipv6(std::string_view texto) {
  const auto bytes = ventrik::red::leer_ipv6(texto);
  if (!bytes) {
    return;
  }
  const std::string escrita = ventrik::red::ipv6_a_texto(*bytes);
  const auto otra_vez = ventrik::red::leer_ipv6(escrita);
  exigir(otra_vez.has_value() && *otra_vez == *bytes);
  exigir(ventrik::red::ipv6_a_texto(*otra_vez) == escrita);
}

}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t largo) {
  const std::string texto(datos, datos + largo);
  revisar_direccion(texto);
  revisar_ipv6(texto);
  return 0;
}
