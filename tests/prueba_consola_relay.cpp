#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <windows.h>

#include "common/protocol/caminos.h"
#include "common/red/red.h"
#include "relay/consola.h"
#include <doctest/doctest.h>

namespace {

using ventrik::protocolo::TipoDeCamino;
namespace red = ventrik::red;
namespace relay = ventrik::relay;

bool se_apaga_en_dos_segundos() {
  for (int i = 0; i < 200; ++i) {
    if (!relay::sigue_andando()) {
      return true;
    }
    Sleep(10);
  }
  return !relay::sigue_andando();
}

void volver_a_encender() {
  const HANDLE evento = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  REQUIRE(evento != nullptr);
  HANDLE espera = nullptr;
  REQUIRE(relay::atender_cierre(evento, espera));
  UnregisterWaitEx(espera, INVALID_HANDLE_VALUE);
  relay::soltar_cierre();
  CloseHandle(evento);
  CHECK(relay::sigue_andando());
}

}

TEST_CASE("CaminoDelEnlaceConIp") {
  const auto camino = relay::camino_del_enlace("203.0.113.5", 7700);
  CHECK(camino.tipo == TipoDeCamino::ipv4);
  CHECK(camino.nombre.empty());
  CHECK(camino.direccion.familia == red::Familia::ipv4);
  CHECK(camino.direccion.ipv4 == 0xCB007105u);
  CHECK(camino.direccion.puerto == 7700);

  const auto esperada = red::leer_direccion("[2001:db8::5]");
  REQUIRE(esperada);
  const auto camino6 = relay::camino_del_enlace("[2001:db8::5]", 7701);
  CHECK(camino6.tipo == TipoDeCamino::ipv6);
  CHECK(camino6.direccion.familia == red::Familia::ipv6);
  CHECK(camino6.direccion.ipv6 == esperada->ipv6);
  CHECK(camino6.direccion.puerto == 7701);
}

TEST_CASE("CaminoDelEnlaceConNombre") {
  const auto camino = relay::camino_del_enlace("ventrik.example.org", 7702);
  CHECK(camino.tipo == TipoDeCamino::nombre);
  CHECK(camino.nombre == "ventrik.example.org");
  CHECK(camino.direccion.ipv4 == 0x7F000001u);
  CHECK(camino.direccion.puerto == 7702);
}

TEST_CASE("CaminoDelEnlaceSinDireccion") {
  red::Inicio inicio;
  REQUIRE(inicio.ok());
  const auto camino = relay::camino_del_enlace("", 7703);
  CHECK(camino.tipo == TipoDeCamino::ipv4);
  CHECK(camino.nombre.empty());
  CHECK(camino.direccion.familia == red::Familia::ipv4);
  CHECK(camino.direccion.puerto == 7703);
  bool es_de_una_placa = camino.direccion.ipv4 == 0x7F000001u;
  for (const auto& placa : red::placas()) {
    for (const auto& ip : placa.ips) {
      if (ip.para_invitar && ip.red.direccion.familia == red::Familia::ipv4 &&
          ip.red.direccion.ipv4 == camino.direccion.ipv4) {
        es_de_una_placa = true;
      }
    }
  }
  CHECK(es_de_una_placa);
}

TEST_CASE("AtenderCierreConEventoApaga") {
  const HANDLE evento = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  REQUIRE(evento != nullptr);
  HANDLE espera = nullptr;
  REQUIRE(relay::atender_cierre(evento, espera));
  CHECK(relay::sigue_andando());
  SetEvent(evento);
  CHECK(se_apaga_en_dos_segundos());
  UnregisterWaitEx(espera, INVALID_HANDLE_VALUE);
  relay::soltar_cierre();
  CloseHandle(evento);
  volver_a_encender();
}

TEST_CASE("SoltarCierreNoTocaElDespertador") {
  red::Inicio inicio;
  REQUIRE(inicio.ok());
  auto despertador = std::make_unique<red::Despertador>();
  REQUIRE(despertador->ok());
  const HANDLE evento = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  REQUIRE(evento != nullptr);
  HANDLE espera = nullptr;
  REQUIRE(relay::atender_cierre(evento, espera, despertador.get()));
  CHECK(relay::sigue_andando());
  relay::soltar_cierre();
  despertador.reset();
  SetEvent(evento);
  CHECK(se_apaga_en_dos_segundos());
  UnregisterWaitEx(espera, INVALID_HANDLE_VALUE);
  CloseHandle(evento);
  volver_a_encender();
}
