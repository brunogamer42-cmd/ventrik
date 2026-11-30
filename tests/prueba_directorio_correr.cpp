#include <atomic>
#include <chrono>
#include <thread>

#include "directorio_vuelta_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;
using vuelta_de_prueba::Montaje;
using std::chrono::milliseconds;
using std::chrono::seconds;

TEST_CASE("VueltaSinTrabajoNoVuelveEnseguida") {
  Montaje montaje;
  montaje.directorio.despertador().despertar();
  montaje.directorio.una_vuelta(milliseconds(500));
  const auto antes = std::chrono::steady_clock::now();
  montaje.directorio.una_vuelta(milliseconds(500));
  const auto tardo = std::chrono::duration_cast<milliseconds>(std::chrono::steady_clock::now() - antes);
  CHECK(tardo >= milliseconds(450));
  CHECK(tardo < seconds(5));
}

TEST_CASE("VueltaConUnDespertarVuelveEnseguida") {
  Montaje montaje;
  montaje.directorio.despertador().despertar();
  const auto antes = std::chrono::steady_clock::now();
  montaje.directorio.una_vuelta(seconds(30));
  const auto tardo = std::chrono::duration_cast<milliseconds>(std::chrono::steady_clock::now() - antes);
  CHECK(tardo < seconds(5));
}

TEST_CASE("CorrerTerminaAlBajarLaBandera") {
  Montaje montaje;
  std::atomic<bool> seguir{true};
  std::thread hilo([&] { montaje.directorio.correr(seguir); });
  std::this_thread::sleep_for(milliseconds(200));
  seguir = false;
  montaje.directorio.despertador().despertar();
  hilo.join();
  CHECK(montaje.registro.veces(EventoDirectorio::cerrando) == 1);
}
