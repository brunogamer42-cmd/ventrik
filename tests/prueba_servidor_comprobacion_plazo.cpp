#include <array>
#include <chrono>
#include <cstdint>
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
using ventrik::servidor::Evento;

namespace {

bool se_cierra(const ventrik::red::Socket& canal, std::chrono::milliseconds limite) {
  const auto hasta = std::chrono::steady_clock::now() + limite;
  while (std::chrono::steady_clock::now() < hasta) {
    const auto falta = std::chrono::duration_cast<std::chrono::milliseconds>(hasta - std::chrono::steady_clock::now());
    if (ventrik::red::esperar(canal, true, false, falta) != ventrik::red::Espera::lista) {
      continue;
    }
    std::array<char, 256> basura{};
    const int leidos = recv(static_cast<SOCKET>(canal.get()), basura.data(), static_cast<int>(basura.size()), 0);
    if (leidos == 0 || (leidos < 0 && WSAGetLastError() != WSAEWOULDBLOCK)) {
      return true;
    }
  }
  return false;
}

bool enviar_bytes(const ventrik::red::Socket& canal, gsl::span<const std::uint8_t> datos) {
  return send(static_cast<SOCKET>(canal.get()), reinterpret_cast<const char*>(datos.data()),
              static_cast<int>(datos.size()), 0) == static_cast<int>(datos.size());
}

std::array<std::uint8_t, ventrik::protocolo::kBytesPedidoDeComprobacion> pedido_de_prueba() {
  ventrik::protocolo::PedidoDeComprobacion pedido;
  pedido.desafio.fill(7);
  pedido.huella = caminos_de_prueba::huella_de(1);
  return ventrik::protocolo::armar_pedido_de_comprobacion(pedido);
}

}

TEST_CASE("ComprobacionIncompletaCuentaComoFalla") {
  ventrik::servidor::Opciones opciones;
  opciones.proteccion.fallas_para_bloquear = 2;
  opciones.codigo_dueno = ventrik::cifrado::CodigoDueno::generar();
  opciones.tiempo_para_comprobacion = 300ms;
  ServidorDePrueba servidor(opciones);
  const auto pedido = pedido_de_prueba();
  for (int i = 0; i < 2; ++i) {
    auto canal = ventrik::red::conectar(servidor.direccion(), 2s);
    REQUIRE(canal.valido());
    REQUIRE(enviar_bytes(canal, gsl::make_span(pedido).first(10)));
    CHECK(se_cierra(canal, 5s));
    CHECK(esperar_que([&] { return servidor.cuantos(Evento::tiempo_vencido) == i + 1; }));
  }
  CHECK(esperar_que([&] { return servidor.cuantos(Evento::bloqueada) == 1; }));
  CHECK(servidor.cuantos(Evento::comprobacion_respondida) == 0);
}
