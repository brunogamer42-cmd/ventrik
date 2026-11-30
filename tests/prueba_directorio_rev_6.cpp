#include <winsock2.h>
#include <windows.h>

#include "libro_de_prueba.h"

using namespace ventrik;
using namespace ventrik::directorio;
using namespace libro_de_prueba;

namespace {

using Estado = TrasComprobar::Estado;

const char* kOrigenA = "203.0.113.20:40000";
const char* kPublicaA = "203.0.113.20:7700";
const char* kOrigenB = "203.0.113.21:41000";
const char* kPublicaB = "203.0.113.21:7700";

OpcionesDirectorio con_un_lugar() {
  OpcionesDirectorio opciones = opciones_amplias();
  opciones.fichas = 1;
  return opciones;
}

}

TEST_CASE("PendienteHonestaSacadaPorLlenoNoCuentaComoFalla") {
  Banco banco(con_un_lugar());
  Libro& libro = banco.libro;
  REQUIRE(anotado(anotar_directa(libro, 1, kOrigenA, kPublicaA, en(0))) != nullptr);
  REQUIRE(anotado(anotar_directa(libro, 2, kOrigenB, kPublicaB, en(1))) != nullptr);
  REQUIRE(libro.por_comprobar(en(1), 10).size() == 2);
  REQUIRE(libro.comprobada(huella(1), true, en(2)).estado == Estado::listada);

  const auto tras = libro.comprobada(huella(2), true, en(3));
  CHECK(tras.estado == Estado::sacada);
  CHECK(tras.ya_paso);
  CHECK(libro.buscar(huella(2)) == nullptr);
  CHECK(libro.cuantas() == 1);
}

TEST_CASE("PendienteQueNoContestaSigueContandoComoFalla") {
  Banco banco(con_un_lugar());
  Libro& libro = banco.libro;
  REQUIRE(anotado(anotar_directa(libro, 1, kOrigenA, kPublicaA, en(0))) != nullptr);
  REQUIRE(libro.por_comprobar(en(0), 10).size() == 1);

  const auto tras = libro.comprobada(huella(1), false, en(1));
  CHECK(tras.estado == Estado::fallo);
  CHECK_FALSE(tras.ya_paso);
  CHECK_FALSE(tras.propia);
}
