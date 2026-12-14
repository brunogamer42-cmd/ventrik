#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "common/protocol/bytes.h"
#include "common/protocol/caminos.h"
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

LibretaDeNodos libreta_de_prueba() {
  LibretaDeNodos libreta;
  for (int j = 0; j < static_cast<int>(kNodosPorCubeta); ++j) {
    REQUIRE((anotar_nodo(libreta, id_de(0x80, static_cast<std::uint8_t>(j)), ipv4(11, 0, j, 1, static_cast<std::uint16_t>(7700 + j)),
                         static_cast<std::uint64_t>(1000 + j)) == Anotado::agregado));
  }
  REQUIRE((anotar_nodo(libreta, id_de(0x80, 50), ipv4(198, 51, 100, 1), 2000) == Anotado::en_espera));
  REQUIRE((anotar_nodo(libreta, id_de(0x40, 1), ipv4(198, 51, 101, 2), 3000) == Anotado::agregado));
  REQUIRE((anotar_nodo(libreta, id_de(0x01, 1), ipv4(192, 0, 2, 10), 4000) == Anotado::agregado));
  return libreta;
}

std::vector<std::uint8_t> bytes_de(const LibretaDeNodos& libreta) {
  Escritor escritor;
  escribir_libreta(escritor, libreta);
  REQUIRE(escritor.ok());
  return std::move(escritor).soltar();
}

void escribir_nodo(Escritor& escritor, const IdDeNodo& id, const red::Direccion& direccion, std::uint64_t visto) {
  escritor.escribir_bytes(id);
  escribir_direccion(escritor, direccion);
  escritor.escribir_u64(visto);
}

void mismos(const std::vector<Nodo>& a, const std::vector<Nodo>& b) {
  REQUIRE(a.size() == b.size());
  for (std::size_t i = 0; i < a.size(); ++i) {
    CHECK((a[i].id == b[i].id));
    CHECK((a[i].direccion == b[i].direccion));
    CHECK(a[i].visto == b[i].visto);
    CHECK(a[i].fallos == 0);
  }
}
}

TEST_CASE("LibretaBytesIdaYVuelta") {
  LibretaDeNodos libreta = libreta_de_prueba();
  anotar_fallo(libreta, id_de(0x40, 1));
  const auto bytes = bytes_de(libreta);
  LibretaDeNodos leida;
  Lector lector(bytes);
  leer_libreta(lector, leida);
  CHECK(lector.terminado());
  mismos(leida.activos, libreta.activos);
  mismos(leida.espera, libreta.espera);

  LibretaDeNodos vacia;
  const auto bytes_vacia = bytes_de(vacia);
  CHECK(bytes_vacia.size() == 4);
  Lector lector_vacia(bytes_vacia);
  leer_libreta(lector_vacia, leida);
  CHECK(lector_vacia.terminado());
  CHECK(leida.activos.empty());
  CHECK(leida.espera.empty());
}

TEST_CASE("LibretaBytesCortadaNoPasa") {
  const auto bytes = bytes_de(libreta_de_prueba());
  for (std::size_t largo = 0; largo < bytes.size(); ++largo) {
    const std::vector<std::uint8_t> cortados(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(largo));
    LibretaDeNodos leida = libreta_de_prueba();
    Lector lector(cortados);
    leer_libreta(lector, leida);
    CHECK(!lector.ok());
    CHECK(leida.activos.empty());
    CHECK(leida.espera.empty());
  }
}

TEST_CASE("LibretaBytesCantidadExageradaNoPasa") {
  Escritor muchos_activos;
  muchos_activos.escribir_u16(static_cast<std::uint16_t>(kMaximoNodosEnLibreta + 1));
  escribir_nodo(muchos_activos, id_de(0x80), ipv4(203, 0, 113, 5), 1);
  muchos_activos.escribir_u16(0);
  LibretaDeNodos leida;
  Lector lector(muchos_activos.datos());
  leer_libreta(lector, leida);
  CHECK(!lector.ok());
  CHECK(leida.activos.empty());

  Escritor mucha_espera;
  mucha_espera.escribir_u16(1);
  escribir_nodo(mucha_espera, id_de(0x80), ipv4(203, 0, 113, 5), 1);
  mucha_espera.escribir_u16(static_cast<std::uint16_t>(kMaximoNodosEnEspera + 1));
  escribir_nodo(mucha_espera, id_de(0x40), ipv4(198, 51, 100, 5), 1);
  Lector lector_espera(mucha_espera.datos());
  leer_libreta(lector_espera, leida);
  CHECK(!lector_espera.ok());
  CHECK(leida.activos.empty());
  CHECK(leida.espera.empty());

  Escritor maximo;
  maximo.escribir_u16(0xFFFF);
  Lector lector_maximo(maximo.datos());
  leer_libreta(lector_maximo, leida);
  CHECK(!lector_maximo.ok());

  LibretaDeNodos demasiados;
  demasiados.activos.resize(kMaximoNodosEnLibreta + 1);
  Escritor no_escribe;
  escribir_libreta(no_escribe, demasiados);
  CHECK(!no_escribe.ok());
  LibretaDeNodos demasiada_espera;
  demasiada_espera.espera.resize(kMaximoNodosEnEspera + 1);
  Escritor tampoco;
  escribir_libreta(tampoco, demasiada_espera);
  CHECK(!tampoco.ok());
}

TEST_CASE("LibretaBytesDescartaNodoPrivado") {
  Escritor escritor;
  escritor.escribir_u16(4);
  escribir_nodo(escritor, id_de(0x80, 1), ipv4(10, 0, 0, 1), 1);
  escribir_nodo(escritor, id_de(0x80, 2), ipv4(127, 0, 0, 1), 1);
  escribir_nodo(escritor, id_de(0x80, 3), ipv4(203, 0, 113, 5, 80), 1);
  escribir_nodo(escritor, id_de(0x80, 4), ipv4(203, 0, 113, 5), 77);
  escritor.escribir_u16(1);
  escribir_nodo(escritor, IdDeNodo{}, ipv4(198, 51, 100, 5), 1);
  REQUIRE(escritor.ok());
  LibretaDeNodos leida;
  Lector lector(escritor.datos());
  leer_libreta(lector, leida);
  CHECK(lector.terminado());
  REQUIRE(leida.activos.size() == 1);
  CHECK((leida.activos[0].id == id_de(0x80, 4)));
  CHECK(leida.activos[0].visto == 77);
  CHECK(leida.espera.empty());
}
