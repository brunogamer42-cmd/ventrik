#include <doctest/doctest.h>

#include "client/bajados.h"

TEST_CASE("Los pedidos y resultados de comprobar archivos bajados vienen vacíos de fábrica") {
  const ventrik::cliente::PedidoDeComprobacion pedido;
  CHECK(pedido.archivo == ventrik::protocolo::IdArchivo{});
  CHECK(pedido.huella == ventrik::protocolo::HuellaArchivo{});
  CHECK(pedido.nombre.empty());
  CHECK(pedido.tamano == 0u);
  CHECK(pedido.ruta.empty());
  CHECK(pedido.carpeta.empty());
  CHECK_FALSE(pedido.para_abrir);
  CHECK_FALSE(pedido.sin_huella_aceptado);
  const ventrik::cliente::ResultadoDeComprobacion resultado;
  CHECK(resultado.resultado == ventrik::cliente::Comprobado::no_esta);
  CHECK(resultado.ruta.empty());
  CHECK_FALSE(resultado.sin_marca);
  const ventrik::cliente::CambiosDeRecordados cambios;
  CHECK_FALSE(cambios.vistas);
  CHECK_FALSE(cambios.guardar);
  CHECK(cambios.para_abrir.empty());
}
