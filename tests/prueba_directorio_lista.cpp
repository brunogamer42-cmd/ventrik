#include <cstddef>
#include <cstdint>
#include <vector>

#include "directorio_listas_de_prueba.h"
#include "common/protocol/bytes.h"
#include "common/protocol/directorio_lista.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;
using namespace directorio_de_prueba;

namespace {

Bytes fichas_escritas(const std::vector<FichaPublica>& fichas) {
  Bytes bytes;
  for (const FichaPublica& ficha : fichas) {
    const Bytes una = escrito(escribir_ficha_publica, ficha);
    bytes.insert(bytes.end(), una.begin(), una.end());
  }
  return bytes;
}

}

TEST_CASE("PedirListaIdaYVuelta") {
  DirectorioPedirLista mensaje;
  mensaje.version = 0x0102030405060708ULL;
  mensaje.prueba_de_trabajo = 0x1112131415161718ULL;
  const Bytes bytes = cuerpo_de(mensaje);
  CHECK(bytes == Bytes{8, 7, 6, 5, 4, 3, 2, 1, 0x18, 0x17, 0x16, 0x15, 0x14, 0x13, 0x12, 0x11});
  const auto leido = leido_como<DirectorioPedirLista>(bytes);
  REQUIRE(leido);
  CHECK(leido->version == 0x0102030405060708ULL);
  CHECK(leido->prueba_de_trabajo == 0x1112131415161718ULL);
}

TEST_CASE("PedirListaMide16") {
  CHECK(cuerpo_de(DirectorioPedirLista{}).size() == 16);
  CHECK(leido_como<DirectorioPedirLista>(Bytes(16, 0)));
  CHECK_FALSE(leido_como<DirectorioPedirLista>(Bytes(15, 0)));
  CHECK_FALSE(leido_como<DirectorioPedirLista>(Bytes(17, 0)));
  CHECK_FALSE(leido_como<DirectorioPedirLista>(Bytes{}));
}

TEST_CASE("ParteDeListaIdaYVuelta") {
  DirectorioParteDeLista mensaje;
  mensaje.version = 5;
  mensaje.parte = 1;
  mensaje.total = 3;
  CHECK(cuerpo_de(mensaje) == Bytes{5, 0, 0, 0, 0, 0, 0, 0, 1, 0, 3, 0, 0, 0});
  mensaje.fichas = {publica_directa(), publica_por_relay()};
  const Bytes bytes = cuerpo_de(mensaje);
  const Bytes fichas = fichas_escritas(mensaje.fichas);
  CHECK(bytes.size() == 14 + fichas.size());
  CHECK(bytes == parte_cruda(5, 1, 3, 2, fichas));
  const auto leido = leido_como<DirectorioParteDeLista>(bytes);
  REQUIRE(leido);
  CHECK(leido->version == 5);
  CHECK(leido->parte == 1);
  CHECK(leido->total == 3);
  REQUIRE(leido->fichas.size() == 2);
  CHECK(leido->fichas[0].huella == huella_de(1));
  CHECK(leido->fichas[1].relay.has_value());
  CHECK(cuerpo_de(*leido) == bytes);
  Bytes de_mas = bytes;
  de_mas.push_back(0);
  CHECK_FALSE(leido_como<DirectorioParteDeLista>(de_mas));
  CHECK_FALSE(leido_como<DirectorioParteDeLista>(Bytes(bytes.begin(), bytes.end() - 1)));
  CHECK_FALSE(leido_como<DirectorioParteDeLista>(parte_cruda(5, 1, 3, 3, fichas)));
}

TEST_CASE("ParteDeListaConTotalCeroNoPasa") {
  DirectorioParteDeLista mensaje;
  mensaje.version = 5;
  mensaje.parte = 0;
  mensaje.total = 0;
  CHECK(no_se_escribe_mensaje(mensaje));
  CHECK_FALSE(leido_como<DirectorioParteDeLista>(parte_cruda(5, 0, 0, 0, {})));
  CHECK(leido_como<DirectorioParteDeLista>(parte_cruda(5, 0, 1, 0, {})));
}

TEST_CASE("ParteDeListaConVeintiunPartesNoPasa") {
  DirectorioParteDeLista mensaje;
  mensaje.version = 5;
  mensaje.parte = 0;
  mensaje.total = 21;
  CHECK(no_se_escribe_mensaje(mensaje));
  CHECK_FALSE(leido_como<DirectorioParteDeLista>(parte_cruda(5, 0, 21, 0, {})));
  CHECK_FALSE(leido_como<DirectorioParteDeLista>(parte_cruda(5, 0, 65535, 0, {})));
  mensaje.total = 20;
  mensaje.parte = 19;
  CHECK_FALSE(no_se_escribe_mensaje(mensaje));
  CHECK(leido_como<DirectorioParteDeLista>(parte_cruda(5, 19, 20, 0, {})));
}

TEST_CASE("ParteDeListaConVersionCeroNoPasa") {
  DirectorioParteDeLista mensaje;
  mensaje.version = 0;
  mensaje.total = 1;
  CHECK(no_se_escribe_mensaje(mensaje));
  CHECK_FALSE(leido_como<DirectorioParteDeLista>(parte_cruda(0, 0, 1, 0, {})));
  CHECK(leido_como<DirectorioParteDeLista>(parte_cruda(1, 0, 1, 0, {})));
}

TEST_CASE("ParteDeListaConParteFueraDelTotalNoPasa") {
  DirectorioParteDeLista mensaje;
  mensaje.version = 5;
  mensaje.total = 3;
  for (const std::uint16_t parte : {std::uint16_t{3}, std::uint16_t{4}, std::uint16_t{20}, std::uint16_t{65535}}) {
    mensaje.parte = parte;
    CHECK(no_se_escribe_mensaje(mensaje));
    CHECK_FALSE(leido_como<DirectorioParteDeLista>(parte_cruda(5, parte, 3, 0, {})));
  }
  CHECK(leido_como<DirectorioParteDeLista>(parte_cruda(5, 2, 3, 0, {})));
}

TEST_CASE("ParteDeListaConMasDe2000FichasNoPasa") {
  DirectorioParteDeLista mensaje;
  mensaje.version = 5;
  mensaje.total = 1;
  mensaje.fichas = fichas_numeradas(2001, false);
  CHECK(no_se_escribe_mensaje(mensaje));
  CHECK_FALSE(leido_como<DirectorioParteDeLista>(parte_cruda(5, 0, 1, 2001, {})));
  CHECK_FALSE(leido_como<DirectorioParteDeLista>(parte_cruda(5, 0, 1, 65535, {})));
  mensaje.fichas = fichas_numeradas(18, true);
  CHECK(no_se_escribe_mensaje(mensaje));
  mensaje.fichas = fichas_numeradas(17, true);
  CHECK_FALSE(no_se_escribe_mensaje(mensaje));
  CHECK(cuerpo_de(mensaje).size() <= kMaximoBytesParte);
}

TEST_CASE("SinCambiosIdaYVuelta") {
  DirectorioSinCambios mensaje;
  mensaje.version = 0x0807060504030201ULL;
  const Bytes bytes = cuerpo_de(mensaje);
  CHECK(bytes == Bytes{1, 2, 3, 4, 5, 6, 7, 8});
  const auto leido = leido_como<DirectorioSinCambios>(bytes);
  REQUIRE(leido);
  CHECK(leido->version == 0x0807060504030201ULL);
  CHECK_FALSE(leido_como<DirectorioSinCambios>(Bytes(7, 0)));
  CHECK_FALSE(leido_como<DirectorioSinCambios>(Bytes(9, 0)));
}
