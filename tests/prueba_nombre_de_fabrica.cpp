#include <cstddef>
#include <string>

#include "common/plegado.h"
#include "common/textos.h"
#include <doctest/doctest.h>

using namespace ventrik;

TEST_CASE("NombreDeFabricaEnCualquierIdioma") {
  REQUIRE(cantidad_idiomas() >= 2);
  for (std::size_t i = 0; i < cantidad_idiomas(); ++i) {
    const std::string de_fabrica(texto(Idioma{i}, Clave::servidor_nombre_de_fabrica));
    CAPTURE(i);
    CHECK(es_nombre_de_fabrica(de_fabrica));
    CHECK(es_nombre_de_fabrica(de_fabrica + "."));
    CHECK(es_nombre_de_fabrica(" " + de_fabrica + " !"));
  }
}

TEST_CASE("NombreDeFabricaConAcentoTambien") {
  CHECK(es_nombre_de_fabrica("M\xC3\xAD servidor"));
  CHECK(es_nombre_de_fabrica("MI SERVIDOR"));
  CHECK(es_nombre_de_fabrica("mi-servidor"));
  CHECK(es_nombre_de_fabrica("My S\xC3\xA9rver"));
}

TEST_CASE("NombreComunNoEsDeFabrica") {
  CHECK_FALSE(es_nombre_de_fabrica(""));
  CHECK_FALSE(es_nombre_de_fabrica("Sala de Bruno"));
  CHECK_FALSE(es_nombre_de_fabrica("Mi servidor 2"));
  CHECK_FALSE(es_nombre_de_fabrica("!!!"));
  CHECK_FALSE(es_nombre_de_fabrica("\xE2\x98\x85\xE2\x98\x85"));
  CHECK_FALSE(es_nombre_de_fabrica("\xFF\xFE"));
}
