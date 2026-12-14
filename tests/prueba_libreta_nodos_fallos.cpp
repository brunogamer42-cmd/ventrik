#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "common/protocol/libreta_nodos.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::protocolo;

namespace {
using IdDeNodo = cifrado::Huella::Bytes;

IdDeNodo id_de(std::uint8_t primero, std::uint8_t segundo = 0) {
  IdDeNodo id{};
  id[0] = primero;
  id[1] = segundo;
  return id;
}

red::Direccion ipv4(int a, int b, int c, int d, std::uint16_t puerto = 7700) {
  red::Direccion direccion;
  direccion.familia = red::Familia::ipv4;
  direccion.ipv4 = (static_cast<std::uint32_t>(a) << 24) | (static_cast<std::uint32_t>(b) << 16) |
                   (static_cast<std::uint32_t>(c) << 8) | static_cast<std::uint32_t>(d);
  direccion.puerto = puerto;
  return direccion;
}

bool esta(const std::vector<Nodo>& nodos, const IdDeNodo& id) {
  return std::any_of(nodos.begin(), nodos.end(), [&id](const Nodo& nodo) { return nodo.id == id; });
}

LibretaDeNodos cubeta_cero_llena() {
  LibretaDeNodos libreta;
  for (int j = 0; j < static_cast<int>(kNodosPorCubeta); ++j) {
    REQUIRE((anotar_nodo(libreta, id_de(0x80, static_cast<std::uint8_t>(j)), ipv4(11, 0, j, 1),
                         static_cast<std::uint64_t>(100 + j)) == Anotado::agregado));
  }
  REQUIRE((anotar_nodo(libreta, id_de(0x80, 50), ipv4(198, 51, 100, 1), 200) == Anotado::en_espera));
  REQUIRE(libreta.activos.size() == kNodosPorCubeta);
  REQUIRE(libreta.espera.size() == 1);
  return libreta;
}
}

TEST_CASE("LibretaFallosViejoQueContestaNoSePierde") {
  LibretaDeNodos libreta = cubeta_cero_llena();
  CHECK((anotar_nodo(libreta, id_de(0x80, 0), ipv4(11, 0, 0, 1), 300) == Anotado::actualizado));
  CHECK(libreta.activos.size() == kNodosPorCubeta);
  CHECK((libreta.activos.back().id == id_de(0x80, 0)));
  CHECK(libreta.activos.back().visto == 300);
  CHECK(esta(libreta.espera, id_de(0x80, 50)));
  CHECK(!esta(libreta.activos, id_de(0x80, 50)));
  for (int k = 1; k < kFallosParaSacarNodo; ++k) {
    anotar_fallo(libreta, id_de(0x80, 0));
  }
  CHECK(esta(libreta.activos, id_de(0x80, 0)));
  CHECK((anotar_nodo(libreta, id_de(0x80, 0), ipv4(11, 0, 0, 1), 400) == Anotado::actualizado));
  CHECK(libreta.activos.back().fallos == 0);
  for (int k = 1; k < kFallosParaSacarNodo; ++k) {
    anotar_fallo(libreta, id_de(0x80, 0));
  }
  CHECK(esta(libreta.activos, id_de(0x80, 0)));
  CHECK(esta(libreta.espera, id_de(0x80, 50)));
}

TEST_CASE("LibretaFallosTresFallosDejanLugarAlDeEspera") {
  LibretaDeNodos libreta = cubeta_cero_llena();
  for (int k = 0; k < kFallosParaSacarNodo; ++k) {
    anotar_fallo(libreta, id_de(0x80, 3));
  }
  CHECK(!esta(libreta.activos, id_de(0x80, 3)));
  CHECK(!esta(libreta.espera, id_de(0x80, 3)));
  CHECK(esta(libreta.activos, id_de(0x80, 50)));
  CHECK(libreta.espera.empty());
  CHECK(libreta.activos.size() == kNodosPorCubeta);
}

TEST_CASE("LibretaFallosSinReemplazoNoSacaAlQueFalla") {
  LibretaDeNodos libreta;
  REQUIRE((anotar_nodo(libreta, id_de(0x80), ipv4(203, 0, 113, 5), 1) == Anotado::agregado));
  for (int k = 0; k < 10; ++k) {
    anotar_fallo(libreta, id_de(0x80));
  }
  REQUIRE(libreta.activos.size() == 1);
  CHECK(libreta.activos[0].fallos == 10);

  LibretaDeNodos llena = cubeta_cero_llena();
  anotar_fallo(llena, id_de(0x80, 50));
  CHECK(llena.espera.empty());
  CHECK(llena.activos.size() == kNodosPorCubeta);
  for (int k = 0; k < kFallosParaSacarNodo; ++k) {
    anotar_fallo(llena, id_de(0x80, 3));
  }
  CHECK(esta(llena.activos, id_de(0x80, 3)));
}

TEST_CASE("LibretaFallosMasCercanosPorXor") {
  LibretaDeNodos libreta;
  const std::uint8_t primeros[] = {0x80, 0xC0, 0x40, 0x01, 0x10};
  int red_distinta = 1;
  for (const std::uint8_t primero : primeros) {
    REQUIRE((anotar_nodo(libreta, id_de(primero), ipv4(11, 0, red_distinta++, 1), 5) == Anotado::agregado));
  }
  const auto tres = nodos_mas_cercanos(libreta, id_de(0xC1), 3);
  REQUIRE(tres.size() == 3);
  CHECK((tres[0].id == id_de(0xC0)));
  CHECK((tres[1].id == id_de(0x80)));
  CHECK((tres[2].id == id_de(0x40)));
  const auto todos = nodos_mas_cercanos(libreta, id_de(0xC1), 10);
  REQUIRE(todos.size() == 5);
  CHECK((todos[3].id == id_de(0x01)));
  CHECK((todos[4].id == id_de(0x10)));
  CHECK(nodos_mas_cercanos(libreta, id_de(0xC1), 0).empty());
}
