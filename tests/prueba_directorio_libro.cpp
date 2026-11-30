#include <winsock2.h>
#include <windows.h>

#include <chrono>

#include "libro_de_prueba.h"

using namespace ventrik;
using namespace ventrik::directorio;
using namespace libro_de_prueba;

TEST_CASE("LibroVacioNoTieneNada") {
  Banco banco;
  Libro& libro = banco.libro;
  CHECK(libro.cuantas() == 0);
  CHECK(libro.listadas() == 0);
  CHECK(libro.llenado().fichas == 0);
  CHECK(libro.llenado().bytes == 0);
  CHECK(libro.llenado().pendientes == 0);
  CHECK(libro.llenado().bytes_pendientes == 0);
  CHECK(libro.buscar(huella(1)) == nullptr);
  CHECK_FALSE(libro.tiene_ip(caminos_de_prueba::ip("203.0.113.9:40000")));
  const auto pedido = pedido_directo();
  CHECK_FALSE(libro.es_renovacion(huella(1), caminos_de_prueba::ip("203.0.113.9:40000"), pedido.ficha));
  const auto por_relay = pedido_por_relay(relay_por_ip("203.0.113.5:7703"));
  CHECK_FALSE(libro.es_renovacion(huella(1), caminos_de_prueba::ip("203.0.113.9:40000"), por_relay.ficha));
}

TEST_CASE("DificultadCeroAlArrancar") {
  OpcionesDirectorio opciones;
  Libro libro(opciones, inicio());
  CHECK(static_cast<int>(libro.dificultad(inicio())) == 0);
  CHECK(static_cast<int>(libro.dificultad(en(1))) == 0);
  CHECK(static_cast<int>(libro.dificultad(en(359))) == 0);
  CHECK(static_cast<int>(libro.dificultad(en(360))) == 0);
  CHECK(static_cast<int>(libro.dificultad(en(100000))) == 0);
  Banco amplio;
  CHECK(static_cast<int>(amplio.libro.dificultad(inicio())) == 0);
  CHECK(static_cast<int>(amplio.libro.dificultad(en(3600))) == 0);
}

TEST_CASE("SinListaLosPrimerosSeisMinutos") {
  OpcionesDirectorio opciones;
  Libro libro(opciones, inicio());
  CHECK(libro.sin_lista_hasta() == en(360));
  Libro mas_tarde(opciones, en(5));
  CHECK(mas_tarde.sin_lista_hasta() == en(365));
  Banco amplio;
  CHECK(amplio.libro.sin_lista_hasta() == inicio());
  OpcionesDirectorio corta;
  corta.sin_lista_al_arrancar = std::chrono::seconds(30);
  Libro con_corta(corta, inicio());
  CHECK(con_corta.sin_lista_hasta() == en(30));
}

TEST_CASE("BajaDeUnaQueNoEstaDaFalso") {
  Banco banco;
  CHECK_FALSE(banco.libro.dar_de_baja(huella(1)));
  CHECK_FALSE(banco.libro.dar_de_baja(huella(200)));
  CHECK(banco.libro.cuantas() == 0);
  CHECK(banco.libro.llenado().pendientes == 0);
}
