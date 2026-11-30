#include <winsock2.h>
#include <windows.h>

#include <cstdint>

#include "libro_de_prueba.h"

using namespace ventrik;
using namespace ventrik::directorio;
using namespace libro_de_prueba;

namespace {

using Estado = TrasComprobar::Estado;

const char* kOrigenA = "203.0.113.20:40000";
const char* kPublicaA = "203.0.113.20:7700";

template <typename T>
auto vuelta_de(const T& pedido, int) -> decltype(static_cast<std::uint64_t>(pedido.vuelta)) {
  return pedido.vuelta;
}

template <typename T>
std::uint64_t vuelta_de(const T&, long) {
  return 0;
}

template <typename L>
auto comprobada_con(L& libro, const Huella& cual, bool bien, Instante ahora, std::uint64_t vuelta, int)
    -> decltype(libro.comprobada_de(cual, bien, ahora, vuelta)) {
  return libro.comprobada_de(cual, bien, ahora, vuelta);
}

template <typename L>
TrasComprobar comprobada_con(L& libro, const Huella& cual, bool bien, Instante ahora, std::uint64_t, long) {
  return libro.comprobada(cual, bien, ahora);
}

}

TEST_CASE("ResultadoViejoNoListaLaFichaNueva") {
  Banco banco;
  Libro& libro = banco.libro;
  REQUIRE(anotado(anotar_directa(libro, 1, kOrigenA, kPublicaA, en(0))) != nullptr);
  const auto lote = libro.por_comprobar(en(0), 10);
  REQUIRE(lote.size() == 1);
  const std::uint64_t vuelta_vieja = vuelta_de(lote[0], 0);

  const RelayDeFicha relay = relay_por_ip("203.0.113.5:7703");
  REQUIRE(anotado(anotar_por_relay(libro, 1, kOrigenA, relay, en(1))) != nullptr);

  const auto tras = comprobada_con(libro, huella(1), true, en(2), vuelta_vieja, 0);
  CHECK(tras.estado == Estado::nada);
  CHECK(libro.listadas() == 0);
  REQUIRE(libro.buscar(huella(1)) != nullptr);
  CHECK_FALSE(libro.buscar(huella(1))->listada);
  CHECK_FALSE(libro.buscar(huella(1))->ya_paso);
  CHECK(libro.por_comprobar(en(2), 10).size() == 1);
}

TEST_CASE("FalloViejoNoSacaLaFichaNueva") {
  Banco banco;
  Libro& libro = banco.libro;
  REQUIRE(anotado(anotar_directa(libro, 1, kOrigenA, kPublicaA, en(0))) != nullptr);
  const auto lote = libro.por_comprobar(en(0), 10);
  REQUIRE(lote.size() == 1);
  const std::uint64_t vuelta_vieja = vuelta_de(lote[0], 0);

  const RelayDeFicha relay = relay_por_ip("203.0.113.5:7703");
  REQUIRE(anotado(anotar_por_relay(libro, 1, kOrigenA, relay, en(1))) != nullptr);

  const auto tras = comprobada_con(libro, huella(1), false, en(2), vuelta_vieja, 0);
  CHECK(tras.estado == Estado::nada);
  CHECK(libro.buscar(huella(1)) != nullptr);
  CHECK(libro.cuantas() == 1);
  CHECK(libro.por_comprobar(en(2), 10).size() == 1);
}

TEST_CASE("ResultadoDeLaVueltaActualSeAplica") {
  Banco banco;
  Libro& libro = banco.libro;
  REQUIRE(anotado(anotar_directa(libro, 1, kOrigenA, kPublicaA, en(0))) != nullptr);
  REQUIRE(anotado(anotar_directa(libro, 1, kOrigenA, kPublicaA, en(5))) != nullptr);
  const auto lote = libro.por_comprobar(en(5), 10);
  REQUIRE(lote.size() == 1);

  const auto tras = comprobada_con(libro, huella(1), true, en(6), vuelta_de(lote[0], 0), 0);
  CHECK(tras.estado == Estado::listada);
  CHECK(libro.listadas() == 1);

  const RelayDeFicha relay = relay_por_ip("203.0.113.5:7703");
  REQUIRE(anotado(anotar_por_relay(libro, 2, kOrigenA, relay, en(7))) != nullptr);
  const auto otro = libro.por_comprobar(en(7), 10);
  REQUIRE(otro.size() == 1);
  CHECK(comprobada_con(libro, huella(2), true, en(8), vuelta_de(otro[0], 0), 0).estado == Estado::listada);
  CHECK(libro.listadas() == 2);
}
