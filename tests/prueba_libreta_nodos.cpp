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

red::Direccion ipv6(std::uint8_t byte5, std::uint8_t byte6, std::uint8_t byte15) {
  red::Direccion direccion;
  direccion.familia = red::Familia::ipv6;
  direccion.ipv6 = {0x2a, 0x00, 0x14, 0x50, 0x40, byte5, byte6, 0, 0, 0, 0, 0, 0, 0, 0, byte15};
  return direccion;
}

std::size_t de_la_red(const LibretaDeNodos& libreta, const red::Direccion& direccion) {
  const red::ClaveDeIp red_buscada = red_del_nodo(direccion);
  std::size_t cuenta = 0;
  for (const auto* lista : {&libreta.activos, &libreta.espera}) {
    for (const Nodo& nodo : *lista) {
      if (red_del_nodo(nodo.direccion) == red_buscada) {
        ++cuenta;
      }
    }
  }
  return cuenta;
}
}

TEST_CASE("LibretaNodosCubetaPorBitsIguales") {
  const IdDeNodo propia{};
  CHECK(cubeta_de(propia, id_de(0x80)) == 0);
  CHECK(cubeta_de(propia, id_de(0x40)) == 1);
  CHECK(cubeta_de(propia, id_de(0x01)) == 7);
  CHECK(cubeta_de(propia, id_de(0x00, 0x80)) == 8);
  IdDeNodo ultimo{};
  ultimo[31] = 1;
  CHECK(cubeta_de(propia, ultimo) == 255);
  CHECK(cubeta_de(propia, propia) == kCubetaPropia);
  CHECK(cubeta_de(id_de(0xC0), id_de(0x80)) == 1);
}

TEST_CASE("LibretaNodosRedEsBarra24YBarra48") {
  CHECK((red_del_nodo(ipv4(203, 0, 113, 5)) == red_del_nodo(ipv4(203, 0, 113, 200, 9000))));
  CHECK((red_del_nodo(ipv4(203, 0, 113, 5)) != red_del_nodo(ipv4(203, 0, 114, 5))));
  CHECK((red_del_nodo(ipv6(0x01, 0x00, 0x01)) == red_del_nodo(ipv6(0x01, 0x77, 0x99))));
  CHECK((red_del_nodo(ipv6(0x01, 0x00, 0x01)) != red_del_nodo(ipv6(0x02, 0x00, 0x01))));
  red::Direccion mapeada;
  mapeada.familia = red::Familia::ipv6;
  mapeada.ipv6 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF, 203, 0, 113, 9};
  CHECK((red_del_nodo(mapeada) == red_del_nodo(ipv4(203, 0, 113, 5))));
}

TEST_CASE("LibretaNodosUnaRedNoLaLlena") {
  LibretaDeNodos libreta;
  for (int i = 1; i <= 100; ++i) {
    anotar_nodo(libreta, id_de(static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(i)), ipv4(203, 0, 113, i), 10);
  }
  CHECK(de_la_red(libreta, ipv4(203, 0, 113, 1)) == kNodosDeUnaRedEnLibreta);
  CHECK(libreta.activos.size() + libreta.espera.size() == kNodosDeUnaRedEnLibreta);
  CHECK((anotar_nodo(libreta, id_de(0x80), ipv4(198, 51, 100, 7), 10) == Anotado::agregado));
}

TEST_CASE("LibretaNodosUnaRedNoLlenaUnaCubeta") {
  LibretaDeNodos libreta;
  for (int i = 1; i <= 10; ++i) {
    anotar_nodo(libreta, id_de(0x80, static_cast<std::uint8_t>(i)), ipv4(203, 0, 113, i), 10);
  }
  CHECK(de_la_red(libreta, ipv4(203, 0, 113, 1)) == kNodosDeUnaRedPorCubeta);
  for (int j = 1; j <= 8; ++j) {
    anotar_nodo(libreta, id_de(0x80, static_cast<std::uint8_t>(100 + j)), ipv4(11, 0, j, 1), 10);
  }
  CHECK(libreta.activos.size() == kNodosPorCubeta);
  CHECK(de_la_red(libreta, ipv4(203, 0, 113, 1)) == kNodosDeUnaRedPorCubeta);
}

TEST_CASE("LibretaNodosNoAceptaPrivadaNiPuertoBajo") {
  LibretaDeNodos libreta;
  red::Direccion con_zona = ipv6(0x01, 0x00, 0x01);
  con_zona.zona = 3;
  red::Direccion enlace_local = ipv6(0x00, 0x00, 0x01);
  enlace_local.ipv6[0] = 0xFE;
  enlace_local.ipv6[1] = 0x80;
  enlace_local.ipv6[2] = 0;
  enlace_local.ipv6[3] = 0;
  enlace_local.ipv6[4] = 0;
  const red::Direccion malas[] = {ipv4(10, 0, 0, 1),      ipv4(192, 168, 1, 1),       ipv4(172, 16, 0, 1),
                                  ipv4(127, 0, 0, 1),     ipv4(100, 64, 0, 1),        ipv4(169, 254, 1, 1),
                                  ipv4(0, 0, 0, 0),       ipv4(203, 0, 113, 5, 80),   ipv4(203, 0, 113, 5, 1023),
                                  con_zona,               enlace_local};
  std::uint8_t segundo = 0;
  for (const red::Direccion& mala : malas) {
    CHECK((anotar_nodo(libreta, id_de(0x80, segundo++), mala, 1) == Anotado::rechazado));
  }
  CHECK(libreta.activos.empty());
  CHECK(libreta.espera.empty());
  CHECK((anotar_nodo(libreta, id_de(0x80, 99), ipv4(203, 0, 113, 5, 1024), 1) == Anotado::agregado));
  CHECK((anotar_nodo(libreta, id_de(0x40, 99), ipv6(0x01, 0x00, 0x01), 1) == Anotado::agregado));
}

TEST_CASE("LibretaNodosNoSeGuardaASiMisma") {
  LibretaDeNodos libreta;
  libreta.propia = id_de(0x55, 7);
  CHECK((anotar_nodo(libreta, libreta.propia, ipv4(203, 0, 113, 5), 1) == Anotado::rechazado));
  CHECK(libreta.activos.empty());
  CHECK(libreta.espera.empty());
  CHECK((anotar_nodo(libreta, id_de(0x55, 8), ipv4(203, 0, 113, 5), 1) == Anotado::agregado));
  CHECK(cubeta_de(libreta.propia, libreta.activos[0].id) == 12);
}
