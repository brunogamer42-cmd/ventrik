#include <winsock2.h>
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

#include "libro_de_prueba.h"

using namespace ventrik;
using namespace ventrik::directorio;
using namespace libro_de_prueba;

namespace {

const char* kOrigenA = "203.0.113.20:40000";
const char* kOrigenB = "203.0.113.21:41000";

bool esta(const std::vector<Huella>& huellas, const Huella& buscada) {
  return std::find(huellas.begin(), huellas.end(), buscada) != huellas.end();
}

Respuesta anotar_n(Libro& libro, int n, const char* origen, const char* ip, Instante ahora) {
  const std::string publica = std::string(ip) + ":" + std::to_string(10000 + n);
  return anotar_directa(libro, n, origen, publica.c_str(), ahora);
}

}

TEST_CASE("VencidaSale") {
  Banco banco;
  Libro& libro = banco.libro;
  REQUIRE(anotado(anotar_n(libro, 1, kOrigenA, "203.0.113.20", en(0))) != nullptr);
  REQUIRE(anotado(anotar_n(libro, 3, kOrigenA, "203.0.113.20", en(0))) != nullptr);
  REQUIRE(libro.comprobada(huella(3), true, en(1)).estado == TrasComprobar::Estado::listada);
  REQUIRE(anotado(anotar_n(libro, 2, kOrigenB, "203.0.113.21", en(100))) != nullptr);
  REQUIRE(libro.cuantas() == 3);
  REQUIRE(libro.listadas() == 1);

  CHECK(libro.vencer(en(119)).empty());
  CHECK(libro.cuantas() == 3);

  const auto vencidas = libro.vencer(en(120));
  CHECK(vencidas.size() == 2);
  CHECK(esta(vencidas, huella(1)));
  CHECK(esta(vencidas, huella(3)));
  CHECK(libro.cuantas() == 1);
  CHECK(libro.listadas() == 0);
  CHECK(libro.llenado().fichas == 0);
  CHECK(libro.llenado().pendientes == 1);
  CHECK(libro.buscar(huella(1)) == nullptr);
  CHECK(libro.buscar(huella(3)) == nullptr);
  CHECK_FALSE(libro.tiene_ip(caminos_de_prueba::ip(kOrigenA)));
  CHECK(libro.tiene_ip(caminos_de_prueba::ip(kOrigenB)));
  CHECK(libro.vencer(en(120)).empty());

  const auto resto = libro.vencer(en(10000));
  REQUIRE(resto.size() == 1);
  CHECK(resto[0] == huella(2));
  CHECK(libro.cuantas() == 0);
  CHECK(libro.llenado().pendientes == 0);
  CHECK(libro.por_comprobar(en(10000), 10).empty());
}

TEST_CASE("ProximoPlazoEsElMasCercano") {
  Banco banco;
  Libro& libro = banco.libro;
  CHECK_FALSE(libro.proximo_vencimiento().has_value());
  CHECK_FALSE(libro.proxima_comprobacion().has_value());

  REQUIRE(anotado(anotar_n(libro, 1, kOrigenA, "203.0.113.20", en(10))) != nullptr);
  REQUIRE(anotado(anotar_n(libro, 2, kOrigenB, "203.0.113.21", en(5))) != nullptr);
  REQUIRE(libro.proximo_vencimiento().has_value());
  CHECK(*libro.proximo_vencimiento() == en(125));
  REQUIRE(libro.proxima_comprobacion().has_value());
  CHECK(*libro.proxima_comprobacion() == en(5));

  REQUIRE(libro.dar_de_baja(huella(2)));
  CHECK(*libro.proximo_vencimiento() == en(130));
  CHECK(*libro.proxima_comprobacion() == en(10));

  REQUIRE(anotado(anotar_n(libro, 1, kOrigenA, "203.0.113.20", en(50))) != nullptr);
  CHECK(*libro.proximo_vencimiento() == en(170));
  CHECK(*libro.proxima_comprobacion() == en(10));

  REQUIRE(libro.dar_de_baja(huella(1)));
  CHECK_FALSE(libro.proximo_vencimiento().has_value());
  CHECK_FALSE(libro.proxima_comprobacion().has_value());
}

TEST_CASE("ComprobandoNoDespiertaLaVuelta") {
  Banco banco;
  Libro& libro = banco.libro;
  REQUIRE(anotado(anotar_n(libro, 1, kOrigenA, "203.0.113.20", en(0))) != nullptr);
  REQUIRE(libro.por_comprobar(en(0), 10).size() == 1);
  CHECK_FALSE(libro.proxima_comprobacion().has_value());
  REQUIRE(libro.proximo_vencimiento().has_value());
  CHECK(*libro.proximo_vencimiento() == en(120));

  REQUIRE(anotado(anotar_n(libro, 2, kOrigenB, "203.0.113.21", en(100))) != nullptr);
  REQUIRE(libro.proxima_comprobacion().has_value());
  CHECK(*libro.proxima_comprobacion() == en(100));

  libro.esperar(huella(1), en(40));
  CHECK(*libro.proxima_comprobacion() == en(40));
  REQUIRE(libro.por_comprobar(en(40), 10).size() == 1);
  CHECK(*libro.proxima_comprobacion() == en(100));

  REQUIRE(libro.comprobada(huella(1), true, en(41)).estado == TrasComprobar::Estado::listada);
  CHECK(*libro.proxima_comprobacion() == en(100));
  REQUIRE(libro.por_comprobar(en(100), 10).size() == 1);
  CHECK(*libro.proxima_comprobacion() == en(641));
}
