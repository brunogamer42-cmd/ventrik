#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>

#include <gsl/gsl>

#include "common/protocol/caminos.h"
#include "common/protocol/huella_lenta.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;

TEST_CASE("Huella lenta: valores de Argon2") {
  CHECK(ventrik::cifrado::es_argon2_valido(kArgon2HuellaLenta));
  CHECK(kArgon2HuellaLenta.memoria_kib == 16 * 1024);
  CHECK(kArgon2HuellaLenta.vueltas == 2);
}

TEST_CASE("Filtro6665 el código lento trae búsqueda y clave de 32 bytes") {
  static_assert(std::is_same<decltype(huella_lenta(std::declval<const CodigoCorto&>())),
                             std::optional<CodigoLento>>::value,
                "huella_lenta del codigo solo");
  static_assert(std::is_same<decltype(prueba_lenta(std::declval<const PruebaLenta&>(),
                                                   std::declval<const ventrik::cifrado::Huella::Bytes&>())),
                             std::optional<PruebaLenta>>::value,
                "prueba_lenta");
  CodigoLento lento;
  CHECK(lento.busqueda.size() == 32);
  CHECK(lento.clave.size() == 32);
}

TEST_CASE("Filtro6666 el código lento sale de Argon2id con sal fija y la prueba ata la clave a la huella") {
  const auto codigo = leer_codigo_corto("K7Q2-XPLM");
  const auto minusculas = leer_codigo_corto("k7q2xplm");
  const auto otro = leer_codigo_corto("K7Q2-XPLN");
  REQUIRE(codigo);
  REQUIRE(minusculas);
  REQUIRE(otro);
  const auto una = huella_lenta(*codigo);
  REQUIRE(una);
  const std::string texto = codigo_a_texto(*codigo);
  const std::string sal = "ventrik-codigo-corto-1";
  std::array<std::uint8_t, 64> esperado{};
  REQUIRE(ventrik::cifrado::derivar_argon2(
      texto, gsl::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(sal.data()), sal.size()),
      kArgon2HuellaLenta, gsl::span<std::uint8_t>(esperado)));
  CHECK(std::equal(una->busqueda.begin(), una->busqueda.end(), esperado.begin()));
  CHECK(std::equal(una->clave.begin(), una->clave.end(), esperado.begin() + 32));
  const auto de_nuevo = huella_lenta(*minusculas);
  REQUIRE(de_nuevo);
  CHECK(de_nuevo->busqueda == una->busqueda);
  CHECK(de_nuevo->clave == una->clave);
  const auto con_otro = huella_lenta(*otro);
  REQUIRE(con_otro);
  CHECK(con_otro->busqueda != una->busqueda);
  CHECK(con_otro->clave != una->clave);
  CodigoCorto roto = *codigo;
  roto[2] = 'q';
  CHECK_FALSE(huella_lenta(roto));

  PruebaLenta clave{};
  clave.fill(0x0B);
  ventrik::cifrado::Huella::Bytes huella{};
  huella.fill(0x22);
  const auto prueba_fija = prueba_lenta(clave, huella);
  REQUIRE(prueba_fija);
  const PruebaLenta hmac_conocido = {0x4c, 0x16, 0x73, 0x97, 0xc0, 0x0c, 0x6a, 0x3b, 0x21, 0xa3, 0x02,
                                     0xfc, 0xe9, 0x94, 0xd9, 0xfa, 0x50, 0x5e, 0x52, 0x52, 0x07, 0x7d,
                                     0x0c, 0xee, 0x49, 0xac, 0x19, 0x1e, 0x13, 0xc1, 0x0c, 0x2b};
  CHECK(*prueba_fija == hmac_conocido);

  const auto prueba = prueba_lenta(una->clave, huella);
  REQUIRE(prueba);
  CHECK(prueba_lenta_valida(*una, huella, *prueba));
  ventrik::cifrado::Huella::Bytes otra_huella = huella;
  otra_huella[31] = 0x23;
  CHECK_FALSE(prueba_lenta_valida(*una, otra_huella, *prueba));
  PruebaLenta tocada = *prueba;
  tocada[0] ^= 1;
  CHECK_FALSE(prueba_lenta_valida(*una, huella, tocada));
  CHECK_FALSE(prueba_lenta_valida(*con_otro, huella, *prueba));
}
