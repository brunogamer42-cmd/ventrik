#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>

#include "directorio_vuelta_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;
using vuelta_de_prueba::Montaje;
using vuelta_de_prueba::opciones_de_prueba;
using std::chrono::milliseconds;

namespace {
void vuelta(Directorio& directorio) {
  const auto listos = std::make_unique<relay::Listos>();
  directorio.armar(*listos, Reloj::now());
  relay::esperar(*listos, milliseconds(200));
  directorio.aceptar(*listos, Reloj::now());
}

void vueltas(Directorio& directorio, int cuantas) {
  for (int i = 0; i < cuantas; ++i) {
    vuelta(directorio);
  }
}

red::Socket conectar_a(std::uint16_t puerto) {
  auto socket = red::conectar(red::Direccion{prueba::kLocal, puerto}, milliseconds(2000));
  REQUIRE(socket.valido());
  return socket;
}

bool la_cerraron(const red::Socket& socket) {
  std::array<std::uint8_t, 16> destino{};
  const auto hasta = std::chrono::steady_clock::now() + std::chrono::seconds(3);
  while (std::chrono::steady_clock::now() < hasta) {
    const auto leido = relay::recibir_tcp(socket, destino);
    if (leido.estado == relay::Lectura::cerrado) {
      return true;
    }
    red::esperar(socket, true, false, milliseconds(50));
  }
  return false;
}
}

TEST_CASE("AceptarSinFichaNoUsaLaReserva") {
  auto opciones = opciones_de_prueba();
  opciones.consultas_en_total = 2;
  opciones.consultas_reservadas = 1;
  opciones.consultas_por_ip = 10;
  opciones.consultas_por_bloque = 10;
  Montaje montaje(opciones);
  const auto primera = conectar_a(montaje.directorio.puerto());
  vueltas(montaje.directorio, 3);
  CHECK(montaje.directorio.consultas() == 1);
  const auto segunda = conectar_a(montaje.directorio.puerto());
  vueltas(montaje.directorio, 3);
  CHECK(montaje.directorio.consultas() == 1);
  CHECK(la_cerraron(segunda));
  std::array<std::uint8_t, 16> destino{};
  CHECK(relay::recibir_tcp(primera, destino).estado == relay::Lectura::esperar);
}

TEST_CASE("AceptarConTopePorIp") {
  auto opciones = opciones_de_prueba();
  opciones.consultas_en_total = 10;
  opciones.consultas_reservadas = 2;
  opciones.consultas_por_ip = 2;
  opciones.consultas_por_bloque = 10;
  Montaje montaje(opciones);
  const auto a = conectar_a(montaje.directorio.puerto());
  const auto b = conectar_a(montaje.directorio.puerto());
  const auto c = conectar_a(montaje.directorio.puerto());
  vueltas(montaje.directorio, 5);
  CHECK(montaje.directorio.consultas() == 2);
  CHECK(la_cerraron(c));
}

TEST_CASE("ArmarPoneLaEscuchaElUdpYElDespertador") {
  Montaje montaje;
  const auto listos = std::make_unique<relay::Listos>();
  montaje.directorio.armar(*listos, Reloj::now());
  CHECK(listos->lectura.fd_count == 3);
  CHECK(listos->escritura.fd_count == 0);
  bool esta_el_despertador = false;
  for (u_int i = 0; i < listos->lectura.fd_count; ++i) {
    esta_el_despertador =
        esta_el_despertador || listos->lectura.fd_array[i] == static_cast<SOCKET>(montaje.directorio.despertador().socket().get());
  }
  CHECK(esta_el_despertador);
}

TEST_CASE("AceptarSinNadieNoCreaConsultas") {
  Montaje montaje;
  vueltas(montaje.directorio, 2);
  CHECK(montaje.directorio.consultas() == 0);
}
