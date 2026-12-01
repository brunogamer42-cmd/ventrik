#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include <winsock2.h>
#include <windows.h>

#include <gsl/gsl>

#include "caminos_de_prueba.h"
#include "common/cifrado/codigo_dueno.h"
#include "common/protocol/ping_publico.h"
#include "common/red/red.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

using namespace prueba;
using namespace std::chrono_literals;

namespace {

ventrik::servidor::Opciones opciones_de_prueba() {
  ventrik::servidor::Opciones opciones;
  opciones.proteccion.fallas_para_bloquear = 1000;
  opciones.codigo_dueno = ventrik::cifrado::CodigoDueno::generar();
  return opciones;
}

std::optional<std::vector<std::uint8_t>> esperar_pong(const ventrik::red::Socket& udp, std::chrono::milliseconds plazo) {
  if (ventrik::red::esperar(udp, true, false, plazo) != ventrik::red::Espera::lista) {
    return std::nullopt;
  }
  std::array<std::uint8_t, 2048> parte{};
  const auto recibido = ventrik::red::recibir_de(udp, parte);
  if (!recibido) {
    return std::nullopt;
  }
  return std::vector<std::uint8_t>(parte.begin(), parte.begin() + static_cast<std::ptrdiff_t>(recibido->largo));
}

ventrik::red::Direccion loopback(std::uint32_t resto, std::uint16_t puerto = 0) {
  ventrik::red::Direccion direccion;
  direccion.ipv4 = 0x7F000000u + resto;
  direccion.puerto = puerto;
  return direccion;
}

}

TEST_CASE("PingPublicoContestaMasChico") {
  ServidorDePrueba servidor(opciones_de_prueba());
  const auto udp = ventrik::red::abrir_udp({kLocal, 0});
  REQUIRE(udp.valido());
  const auto ping = ventrik::protocolo::armar_ping_publico(0x1122334455667788ull);
  REQUIRE(ping.size() == ventrik::protocolo::kBytesPingPublico);
  REQUIRE(ventrik::red::enviar_a(udp, servidor.direccion(), ping));
  const auto pong = esperar_pong(udp, 3s);
  REQUIRE(pong.has_value());
  CHECK(pong->size() == ventrik::protocolo::kBytesPongPublico);
  CHECK(pong->size() < ping.size());
  const auto numero = ventrik::protocolo::leer_pong_publico(*pong);
  REQUIRE(numero.has_value());
  CHECK(*numero == 0x1122334455667788ull);
}

TEST_CASE("PingPublicoConTopeTotal") {
  ServidorDePrueba servidor(opciones_de_prueba());
  std::vector<ventrik::red::Socket> sockets;
  const auto inicio = std::chrono::steady_clock::now();
  for (std::uint32_t i = 0; i < 200; ++i) {
    auto udp = ventrik::red::abrir_udp(loopback(0x00010000u + 1 + i));
    REQUIRE(udp.valido());
    REQUIRE(ventrik::red::enviar_a(udp, servidor.direccion(), ventrik::protocolo::armar_ping_publico(i + 1)));
    sockets.push_back(std::move(udp));
  }
  const double segundos = std::chrono::duration<double>(std::chrono::steady_clock::now() - inicio).count();
  std::size_t pongs = 0;
  for (const auto& udp : sockets) {
    if (esperar_pong(udp, 20ms)) {
      ++pongs;
    }
  }
  CHECK(pongs >= 45);
  CHECK(static_cast<double>(pongs) <= 50.0 + 50.0 * segundos + 2.0);
  CHECK(pongs < 200);
}

TEST_CASE("PingDesdePuertoBajoNoContesta") {
  ServidorDePrueba servidor(opciones_de_prueba());
  ventrik::red::Socket bajo;
  for (std::uint16_t puerto = 1022; puerto > 1000 && !bajo.valido(); --puerto) {
    bajo = ventrik::red::abrir_udp({kLocal, puerto});
  }
  REQUIRE(bajo.valido());
  REQUIRE(ventrik::red::enviar_a(bajo, servidor.direccion(), ventrik::protocolo::armar_ping_publico(7)));
  CHECK_FALSE(esperar_pong(bajo, 500ms).has_value());
  const auto normal = ventrik::red::abrir_udp({kLocal, 0});
  REQUIRE(normal.valido());
  REQUIRE(ventrik::red::enviar_a(normal, servidor.direccion(), ventrik::protocolo::armar_ping_publico(8)));
  CHECK(esperar_pong(normal, 3s).has_value());
}
