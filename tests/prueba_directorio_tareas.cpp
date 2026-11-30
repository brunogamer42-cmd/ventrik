#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "directorio_vuelta_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;
using vuelta_de_prueba::Bombeo;
using vuelta_de_prueba::Montaje;
using vuelta_de_prueba::anotar_en;
using vuelta_de_prueba::servidor_nuevo;
using std::chrono::hours;

namespace {
std::vector<NombreConocido> nombres(std::size_t desde, std::size_t cuantos) {
  std::vector<NombreConocido> lista;
  for (std::size_t i = desde; i < desde + cuantos; ++i) {
    lista.push_back(NombreConocido{"Sala " + std::to_string(i), caminos_de_prueba::huella_de(static_cast<std::uint8_t>(i))});
  }
  return lista;
}
}

TEST_CASE("NombresPorGuardarConTope") {
  std::vector<NombreConocido> cola;
  juntar_nombres(cola, nombres(0, 2001), 2000);
  REQUIRE(cola.size() == 2000);
  CHECK(cola.front().nombre == "Sala 0");
  CHECK(cola.back().nombre == "Sala 1999");

  std::vector<NombreConocido> casi_llena = nombres(0, 1990);
  juntar_nombres(casi_llena, nombres(5000, 20), 2000);
  REQUIRE(casi_llena.size() == 2000);
  CHECK(casi_llena[1990].nombre == "Sala 5000");
  CHECK(casi_llena.back().nombre == "Sala 5009");

  std::vector<NombreConocido> llena = nombres(0, 2000);
  juntar_nombres(llena, nombres(9000, 5), 2000);
  CHECK(llena.size() == 2000);
  CHECK(llena.back().nombre == "Sala 1999");

  std::vector<NombreConocido> vacia;
  juntar_nombres(vacia, {}, 2000);
  CHECK(vacia.empty());
  juntar_nombres(vacia, nombres(0, 3), 0);
  CHECK(vacia.empty());
}

TEST_CASE("TareasSinBaseNoFallan") {
  Montaje montaje;
  const auto ahora = Reloj::now();
  montaje.directorio.vencer(ahora);
  montaje.directorio.guardar_nombres(ahora);
  montaje.directorio.avanzar_pruebas(ahora);
  CHECK(montaje.directorio.libro().cuantas() == 0);
  CHECK(montaje.directorio.consultas() == 0);
  CHECK(montaje.registro.veces(EventoDirectorio::error_base) == 0);
  CHECK(montaje.registro.veces(EventoDirectorio::vencido) == 0);

  const auto manana = ahora + hours(25);
  montaje.directorio.guardar_nombres(manana);
  CHECK(montaje.registro.veces(EventoDirectorio::error_base) == 0);
  CHECK(montaje.directorio.proximo_despertar(manana) >= std::chrono::duration_cast<std::chrono::milliseconds>(hours(23)));
}

TEST_CASE("VencerSacaLasFichasVencidas") {
  Montaje montaje;
  const auto puerto = montaje.directorio.puerto();
  const auto huella = montaje.directorio.huella();
  auto ficha = directorio_de_prueba::anotada_por_relay();
  ficha.relay = directorio_de_prueba::relay_de_ficha_por_ip("203.0.113.9:7703");
  {
    Bombeo<false> bombeo(montaje.directorio);
    const auto anotado = anotar_en(puerto, huella, servidor_nuevo(), ficha);
    CHECK(anotado.estado == protocolo::EstadoDeAnotacion::pendiente);
  }
  REQUIRE(montaje.directorio.libro().cuantas() == 1);
  montaje.directorio.vencer(Reloj::now());
  CHECK(montaje.directorio.libro().cuantas() == 1);
  CHECK(montaje.registro.veces(EventoDirectorio::vencido) == 0);
  montaje.directorio.vencer(Reloj::now() + hours(2));
  CHECK(montaje.directorio.libro().cuantas() == 0);
  CHECK(montaje.registro.veces(EventoDirectorio::vencido) == 1);
}
