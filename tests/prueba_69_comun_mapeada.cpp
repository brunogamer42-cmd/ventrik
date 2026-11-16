#include <array>
#include <chrono>
#include <cstdint>

#include "common/red/red.h"
#include <doctest/doctest.h>

using namespace ventrik::red;
using namespace std::chrono_literals;

namespace {

constexpr std::uint32_t kLocal = 0x7F000001;

Direccion mapeada(std::uint16_t puerto) {
  Direccion d;
  d.familia = Familia::ipv6;
  d.ipv6 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 127, 0, 0, 1};
  d.puerto = puerto;
  return d;
}

}  // namespace

TEST_CASE("Mapeada: una IPv4 escrita como IPv6 sirve para escuchar y para UDP") {
  const auto escucha = escuchar(mapeada(0));
  REQUIRE(escucha.valido());
  CHECK(direccion_local(escucha)->familia == Familia::ipv4);

  const auto b = abrir_udp(mapeada(0));
  REQUIRE(b.valido());
  const auto dir_b = direccion_local(b);
  REQUIRE(dir_b);
  CHECK(dir_b->familia == Familia::ipv4);
  const auto a = abrir_udp(Direccion{kLocal, 0});
  REQUIRE(a.valido());
  const std::array<std::uint8_t, 3> datos = {1, 2, 3};
  std::array<std::uint8_t, 16> recibido{};
  REQUIRE(enviar_a(a, mapeada(dir_b->puerto), datos));
  REQUIRE(esperar(b, true, false, 2s) == Espera::lista);
  CHECK(recibir_de(b, recibido)->largo == 3);

  const auto compartido = abrir_udp_compartido(mapeada(0));
  REQUIRE(compartido.valido());
  CHECK(direccion_local(compartido)->familia == Familia::ipv4);
}

TEST_CASE("Mapeada: una IPv4 escrita como IPv6 sirve para conectar, con origen IPv4 o sin origen") {
  const auto escucha = escuchar(Direccion{kLocal, 0});
  REQUIRE(escucha.valido());
  const Direccion destino = mapeada(direccion_local(escucha)->puerto);
  const Direccion origen4{kLocal, 0};
  REQUIRE(conectar(destino, 2s).valido());
  REQUIRE(conectar(destino, 2s, nullptr, &origen4).valido());
  const std::array<Direccion, 1> destinos = {destino};
  const auto ganador = conectar_a_alguna(destinos, 2s, nullptr, &origen4);
  REQUIRE(ganador);
  CHECK(ganador->destino == destino);
  CHECK(empezar_a_conectar(destino).valido());

  const auto b = abrir_udp(Direccion{kLocal, 0});
  REQUIRE(b.valido());
  const Direccion destino_udp = mapeada(direccion_local(b)->puerto);
  const auto conectado = conectar_udp(destino_udp, &origen4);
  REQUIRE(conectado.valido());
  const std::array<std::uint8_t, 3> datos = {1, 2, 3};
  std::array<std::uint8_t, 16> recibido{};
  REQUIRE(enviar_a(conectado, destino_udp, datos));
  REQUIRE(esperar(b, true, false, 2s) == Espera::lista);
  CHECK(recibir_de(b, recibido)->largo == 3);
}
