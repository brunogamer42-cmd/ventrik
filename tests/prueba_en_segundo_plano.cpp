#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <thread>
#include <vector>

#include "common/protocol/directorio.h"
#include "common/protocol/relay.h"
#include "server/anotaciones.h"
#include "servidor_de_prueba.h"
#include <windows.h>
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::servidor;
using std::chrono::milliseconds;
using std::chrono::seconds;

namespace {
protocolo::RelayDesafio desafio_de(std::uint8_t dificultad) {
  protocolo::RelayDesafio desafio;
  for (std::size_t i = 0; i < desafio.desafio.size(); ++i) {
    desafio.desafio[i] = static_cast<std::uint8_t>(i + 1);
  }
  desafio.dificultad = dificultad;
  return desafio;
}

cifrado::Huella::Bytes huella_de_prueba() {
  cifrado::Huella::Bytes huella{};
  huella.fill(7);
  return huella;
}
}

TEST_CASE("PruebaEnSegundoPlanoEncuentraConDificultadBaja") {
  PruebaEnSegundoPlano trabajo;
  const auto desafio = desafio_de(6);
  const auto huella = huella_de_prueba();
  CHECK_FALSE(trabajo.trabajando());
  CHECK_FALSE(trabajo.tomar().has_value());
  REQUIRE(trabajo.empezar(desafio, huella));
  CHECK(trabajo.trabajando());
  std::optional<std::uint64_t> encontrada;
  CHECK(prueba::esperar_que(
      [&] {
        encontrada = trabajo.tomar();
        return encontrada.has_value();
      },
      seconds(20)));
  REQUIRE(encontrada.has_value());
  CHECK(protocolo::prueba_de_trabajo_valida(desafio.desafio, huella, *encontrada, desafio.dificultad));
  CHECK_FALSE(trabajo.trabajando());
  CHECK_FALSE(trabajo.tomar().has_value());
}

TEST_CASE("PruebaEnSegundoPlanoCancelaRapido") {
  PruebaEnSegundoPlano trabajo;
  REQUIRE(trabajo.empezar(desafio_de(20), huella_de_prueba()));
  CHECK(trabajo.trabajando());
  std::this_thread::sleep_for(milliseconds(20));
  const auto antes = std::chrono::steady_clock::now();
  trabajo.cancelar();
  const auto tardo = std::chrono::steady_clock::now() - antes;
  CHECK(tardo < milliseconds(50));
  CHECK_FALSE(trabajo.trabajando());
  CHECK_FALSE(trabajo.tomar().has_value());
}

TEST_CASE("DificultadMayorQueVeinteNoEmpieza") {
  PruebaEnSegundoPlano trabajo;
  CHECK_FALSE(trabajo.empezar(desafio_de(21), huella_de_prueba()));
  CHECK_FALSE(trabajo.trabajando());
  CHECK_FALSE(trabajo.empezar(desafio_de(24), huella_de_prueba()));
  CHECK_FALSE(trabajo.empezar(desafio_de(255), huella_de_prueba()));
  CHECK_FALSE(trabajo.trabajando());
  CHECK_FALSE(trabajo.tomar().has_value());
  CHECK(trabajo.empezar(desafio_de(protocolo::kMaximaDificultadAceptada), huella_de_prueba()));
  CHECK(trabajo.trabajando());
  trabajo.cancelar();
  CHECK_FALSE(trabajo.trabajando());
}

TEST_CASE("NoEmpiezaDosVeces") {
  PruebaEnSegundoPlano trabajo;
  REQUIRE(trabajo.empezar(desafio_de(20), huella_de_prueba()));
  CHECK_FALSE(trabajo.empezar(desafio_de(4), huella_de_prueba()));
  CHECK(trabajo.trabajando());
  trabajo.cancelar();
  CHECK_FALSE(trabajo.trabajando());
  CHECK(trabajo.empezar(desafio_de(4), huella_de_prueba()));
  trabajo.cancelar();
}

TEST_CASE("CancelarNoEsperaLaTanda") {
  PruebaEnSegundoPlano trabajo;
  std::atomic<bool> parar{false};
  std::vector<std::thread> ocupados;
  const std::size_t cuantos = std::max<std::size_t>(2, std::thread::hardware_concurrency());
  for (std::size_t i = 0; i < cuantos; ++i) {
    ocupados.emplace_back([&parar] {
      std::uint64_t cuenta = 0;
      while (!parar) {
        cuenta = cuenta * 6364136223846793005ULL + 1442695040888963407ULL;
        if (cuenta == 42) {
          std::this_thread::yield();
        }
      }
    });
  }
  REQUIRE(trabajo.empezar(desafio_de(20), huella_de_prueba()));
  std::this_thread::sleep_for(milliseconds(100));
  const int prioridad = GetThreadPriority(GetCurrentThread());
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
  const auto antes = std::chrono::steady_clock::now();
  trabajo.cancelar();
  const auto tardo = std::chrono::steady_clock::now() - antes;
  SetThreadPriority(GetCurrentThread(), prioridad);
  parar = true;
  for (auto& hilo : ocupados) {
    hilo.join();
  }
  CHECK(tardo < milliseconds(5));
  CHECK_FALSE(trabajo.trabajando());
}

TEST_CASE("DestruirMientrasCalculaNoRompe") {
  {
    PruebaEnSegundoPlano trabajo;
    REQUIRE(trabajo.empezar(desafio_de(20), huella_de_prueba()));
    std::this_thread::sleep_for(milliseconds(20));
  }
  std::this_thread::sleep_for(milliseconds(200));
  PruebaEnSegundoPlano otra;
  CHECK_FALSE(otra.trabajando());
  CHECK(otra.empezar(desafio_de(4), huella_de_prueba()));
  CHECK(prueba::esperar_que([&] { return otra.tomar().has_value(); }, seconds(20)));
}
