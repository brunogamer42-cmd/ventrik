#include <winsock2.h>
#include <windows.h>

#include <cstddef>

#include "libro_de_prueba.h"

using namespace ventrik;
using namespace ventrik::directorio;
using namespace libro_de_prueba;

namespace {

using Estado = TrasComprobar::Estado;

const char* kOrigenA = "203.0.113.20:40000";
const char* kPublicaA = "203.0.113.20:7700";

Respuesta anotar_grande(Libro& libro, Instante ahora) {
  auto pedido = pedido_directo("Servidor", caminos_de_prueba::ip(kPublicaA).puerto);
  pedido.ficha.ficha = directorio_de_prueba::ficha_maxima();
  return libro.anotar(pedido, huella(1), caminos_de_prueba::ip(kOrigenA), 12, eleccion_directa(kPublicaA), ahora);
}

void listar_chica(Libro& libro) {
  REQUIRE(anotado(anotar_directa(libro, 1, kOrigenA, kPublicaA, en(0))) != nullptr);
  REQUIRE(libro.por_comprobar(en(0), 10).size() == 1);
  REQUIRE(libro.comprobada(huella(1), true, en(1)).estado == Estado::listada);
}

}

TEST_CASE("RenovacionQueCreceNoPasaElTopeDeBytes") {
  Banco banco;
  Libro& libro = banco.libro;
  listar_chica(libro);
  const std::size_t chica = libro.llenado().bytes;
  REQUIRE(chica > 0);
  banco.opciones.bytes_de_fichas = chica + 200;

  const auto respuesta = anotar_grande(libro, en(30));
  REQUIRE(negado(respuesta) != nullptr);
  CHECK(negado(respuesta)->motivo == MotivoDirectorio::lleno);
  CHECK(libro.llenado().bytes == chica);
  CHECK(libro.llenado().bytes <= banco.opciones.bytes_de_fichas);
  REQUIRE(libro.buscar(huella(1)) != nullptr);
  CHECK(libro.buscar(huella(1))->bytes == chica);
  CHECK(libro.buscar(huella(1))->listada);
}

TEST_CASE("RenovacionPendienteQueCreceNoPasaElTopeDeBytes") {
  Banco banco;
  Libro& libro = banco.libro;
  REQUIRE(anotado(anotar_directa(libro, 1, kOrigenA, kPublicaA, en(0))) != nullptr);
  const std::size_t chica = libro.llenado().bytes_pendientes;
  REQUIRE(chica > 0);
  banco.opciones.bytes_de_pendientes = chica + 200;

  const auto respuesta = anotar_grande(libro, en(30));
  REQUIRE(negado(respuesta) != nullptr);
  CHECK(libro.llenado().bytes_pendientes == chica);
  CHECK(libro.llenado().bytes_pendientes <= banco.opciones.bytes_de_pendientes);
}

TEST_CASE("RenovacionDelMismoTamanoSigueEntrando") {
  Banco banco;
  Libro& libro = banco.libro;
  listar_chica(libro);
  const std::size_t chica = libro.llenado().bytes;
  banco.opciones.bytes_de_fichas = chica;

  const auto respuesta = anotar_directa(libro, 1, kOrigenA, kPublicaA, en(30));
  REQUIRE(anotado(respuesta) != nullptr);
  CHECK(anotado(respuesta)->estado == EstadoDeAnotacion::listado);
  CHECK(libro.llenado().bytes == chica);
}
