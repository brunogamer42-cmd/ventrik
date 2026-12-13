#include <winsock2.h>
#include <windows.h>

#include <chrono>
#include <string>

#include "libro_de_prueba.h"

using namespace ventrik;
using namespace ventrik::directorio;
using namespace libro_de_prueba;

namespace {

using Estado = TrasComprobar::Estado;

Respuesta de_la_casa(Libro& libro, int n, const char* origen, int puerto, Instante ahora) {
  const std::string publica = "203.0.113.50:" + std::to_string(puerto);
  Eleccion eleccion = eleccion_directa(publica.c_str());
  eleccion.propia = true;
  eleccion.para_comprobar = caminos_de_prueba::camino_ip(("192.168.1.10:" + std::to_string(puerto)).c_str());
  return libro.anotar(pedido_directo("Casa", static_cast<std::uint16_t>(puerto)), huella(n),
                      caminos_de_prueba::ip(origen), 12, eleccion, ahora);
}

Respuesta anotar_casa(Libro& libro, int n, const char* origen, Instante ahora) {
  return de_la_casa(libro, n, origen, 7700, ahora);
}

void listar_casa(Libro& libro, int n, const char* origen, Instante ahora) {
  REQUIRE(anotado(anotar_casa(libro, n, origen, ahora)) != nullptr);
  REQUIRE(libro.comprobada(huella(n), true, ahora).estado == Estado::listada);
}

}

TEST_CASE("MismaCasaOtraHuellaNoSacaLaListadaAntesDeComprobar") {
  Banco banco;
  listar_casa(banco.libro, 1, "192.168.1.10:40000", en(1));
  REQUIRE(anotado(anotar_casa(banco.libro, 2, "192.168.1.10:41000", en(5))) != nullptr);
  REQUIRE(banco.libro.buscar(huella(1)) != nullptr);
  CHECK(banco.libro.buscar(huella(1))->listada);
  CHECK(banco.libro.cuantas() == 2);
  CHECK(banco.libro.comprobada(huella(2), false, en(10)).estado == Estado::fallo);
  REQUIRE(banco.libro.buscar(huella(1)) != nullptr);
  CHECK(banco.libro.buscar(huella(1))->listada);
  CHECK(banco.libro.comprobada(huella(2), false, en(100)).estado == Estado::fallo);
  REQUIRE(banco.libro.buscar(huella(1)) != nullptr);
  CHECK(banco.libro.buscar(huella(1))->listada);
  CHECK(banco.libro.comprobada(huella(2), false, en(300)).estado == Estado::sacada);
  CHECK(banco.libro.buscar(huella(2)) == nullptr);
  REQUIRE(banco.libro.buscar(huella(1)) != nullptr);
  CHECK(banco.libro.buscar(huella(1))->listada);
  CHECK(banco.libro.cuantas() == 1);
  CHECK(banco.libro.listadas() == 1);
}

TEST_CASE("ViejaVenceYOtraPcNoSeCuela") {
  Banco banco;
  listar_casa(banco.libro, 1, "192.168.1.10:40000", en(1));
  REQUIRE(anotado(anotar_casa(banco.libro, 2, "192.168.1.10:41000", en(150))) != nullptr);
  const auto vencidas = banco.libro.vencer(en(200));
  REQUIRE(vencidas.size() == 1);
  CHECK(banco.libro.buscar(huella(1)) == nullptr);
  REQUIRE(banco.libro.buscar(huella(2)) != nullptr);
  const auto tercera = anotar_casa(banco.libro, 3, "192.168.1.11:40000", en(210));
  const auto* no = negado(tercera);
  REQUIRE(no != nullptr);
  CHECK(no->motivo == MotivoDirectorio::no_permitido);
  CHECK(no->segundos_de_espera == 600);
  CHECK(banco.libro.buscar(huella(3)) == nullptr);
  CHECK(banco.libro.buscar(huella(2)) != nullptr);
}

TEST_CASE("TerceraHuellaReemplazaALaQueQuedo") {
  Banco banco;
  listar_casa(banco.libro, 1, "192.168.1.10:40000", en(1));
  REQUIRE(anotado(anotar_casa(banco.libro, 2, "192.168.1.10:41000", en(5))) != nullptr);
  REQUIRE(banco.libro.comprobada(huella(2), true, en(6)).estado == Estado::listada);
  REQUIRE(anotado(anotar_casa(banco.libro, 3, "192.168.1.10:42000", en(10))) != nullptr);
  REQUIRE(banco.libro.comprobada(huella(3), true, en(11)).estado == Estado::listada);
  CHECK(banco.libro.cuantas() == 1);
  CHECK(banco.libro.buscar(huella(1)) == nullptr);
  CHECK(banco.libro.buscar(huella(2)) == nullptr);
  CHECK(banco.libro.buscar(huella(3)) != nullptr);
}

TEST_CASE("ReemplazoConDirectorioLlenoPasa") {
  OpcionesDirectorio opciones = opciones_amplias();
  opciones.fichas = 1;
  Banco banco(opciones);
  listar_casa(banco.libro, 1, "192.168.1.10:40000", en(1));
  const auto segunda = anotar_casa(banco.libro, 2, "192.168.1.10:41000", en(5));
  REQUIRE(anotado(segunda) != nullptr);
  const auto tras = banco.libro.comprobada(huella(2), true, en(6));
  CHECK(tras.estado == Estado::listada);
  CHECK(banco.libro.buscar(huella(1)) == nullptr);
  REQUIRE(banco.libro.buscar(huella(2)) != nullptr);
  CHECK(banco.libro.buscar(huella(2))->listada);
  CHECK(banco.libro.listadas() == 1);
}

TEST_CASE("NuevaPasaYLaViejaSaleEnElMismoPaso") {
  Banco banco;
  listar_casa(banco.libro, 1, "192.168.1.10:40000", en(1));
  REQUIRE(anotado(anotar_casa(banco.libro, 2, "192.168.1.10:41000", en(5))) != nullptr);
  CHECK(banco.libro.cuantas() == 2);
  const auto tras = banco.libro.comprobada(huella(2), true, en(6));
  CHECK(tras.estado == Estado::listada);
  CHECK(banco.libro.cuantas() == 1);
  CHECK(banco.libro.listadas() == 1);
  CHECK(banco.libro.llenado().fichas == 1);
  CHECK(banco.libro.llenado().pendientes == 0);
}

TEST_CASE("CuatroListadasYUnaReinstaladaDaDemasiadosDesdeTuRed") {
  OpcionesDirectorio opciones = opciones_amplias();
  opciones.fichas_por_ip = 4;
  Banco banco(opciones);
  for (int n = 1; n <= 4; ++n) {
    REQUIRE(anotado(de_la_casa(banco.libro, n, "192.168.1.10:40000", 7700 + n, en(n))) != nullptr);
    REQUIRE(banco.libro.comprobada(huella(n), true, en(n)).estado == Estado::listada);
  }
  const auto quinta = de_la_casa(banco.libro, 5, "192.168.1.10:41000", 7701, en(10));
  const auto* no = negado(quinta);
  MESSAGE("m2 aceptado: con 4 listadas desde una casa, reinstalar una con otra huella da "
          << (no != nullptr ? "negado" : "anotado"));
  REQUIRE(no != nullptr);
  CHECK(no->motivo == MotivoDirectorio::demasiados_desde_tu_red);
  CHECK(banco.libro.cuantas() == 4);
  CHECK(banco.libro.listadas() == 4);
}
