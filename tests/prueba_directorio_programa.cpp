#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "directorio_vuelta_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;
using vuelta_de_prueba::Montaje;
using vuelta_de_prueba::opciones_de_prueba;
using vuelta_de_prueba::sin_nombres;
using std::chrono::hours;
using std::chrono::seconds;

TEST_CASE("DirectorioEscuchaEnUnPuerto") {
  Montaje montaje;
  CHECK(montaje.directorio.puerto() != 0);
  CHECK(montaje.directorio.consultas() == 0);
  CHECK(montaje.directorio.huella() == montaje.identidad.huella());
  CHECK(montaje.registro.veces(EventoDirectorio::arranco) == 1);
  CHECK(montaje.directorio.despertador().ok());
  CHECK(montaje.directorio.libro().cuantas() == 0);

  auto ocupado = opciones_de_prueba();
  ocupado.escuchar.puerto = montaje.directorio.puerto();
  auto otra_identidad = prueba::identidad_nueva();
  RegistroDelDirectorio otro_registro(elegir_idioma("es"), [](const std::string&) {});
  Directorio repetido(otra_identidad, ocupado, nullptr, otro_registro, sin_nombres, vuelta_de_prueba::sin_redes);
  CHECK_FALSE(repetido.escuchar());
  CHECK(repetido.puerto() == 0);
  CHECK(otro_registro.veces(EventoDirectorio::arranco) == 0);
}

TEST_CASE("DirectorioDuermeSinTrabajo") {
  Montaje montaje;
  const auto espera = montaje.directorio.proximo_despertar(Reloj::now());
  CHECK(espera >= std::chrono::duration_cast<std::chrono::milliseconds>(hours(1)));
  CHECK(espera <= std::chrono::duration_cast<std::chrono::milliseconds>(hours(25)));
}

TEST_CASE("RedesPropiasSeRehacen") {
  std::size_t llamadas = 0;
  auto identidad = prueba::identidad_nueva();
  RegistroDelDirectorio registro(elegir_idioma("es"), [](const std::string&) {});
  Directorio directorio(identidad, opciones_de_prueba(), nullptr, registro, sin_nombres, [&llamadas] {
    ++llamadas;
    return std::vector<red::Subred>{};
  });
  CHECK(llamadas == 1);
  const Instante base = Reloj::now() + hours(1);
  directorio.rehacer_redes(base, true);
  CHECK(llamadas == 2);
  directorio.rehacer_redes(base + seconds(10), true);
  CHECK(llamadas == 2);
  directorio.rehacer_redes(base + seconds(59), true);
  CHECK(llamadas == 2);
  directorio.rehacer_redes(base + seconds(61), true);
  CHECK(llamadas == 3);
  directorio.rehacer_redes(base + seconds(62), false);
  CHECK(llamadas == 4);
}
