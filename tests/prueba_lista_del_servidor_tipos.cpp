#include <cstdint>

#include "common/protocol/mensajes.h"
#include "common/protocol/pedidos.h"
#include <doctest/doctest.h>

using ventrik::protocolo::TipoMensaje;
using ventrik::protocolo::es_pedido;

namespace {
std::uint16_t numero(TipoMensaje tipo) { return static_cast<std::uint16_t>(tipo); }
}

TEST_CASE("PedidosDeListaSonPedidos") {
  CHECK(numero(TipoMensaje::pedir_config_de_lista) == 123);
  CHECK(numero(TipoMensaje::cambiar_config_de_lista) == 124);
  CHECK(es_pedido(numero(TipoMensaje::pedir_config_de_lista)));
  CHECK(es_pedido(numero(TipoMensaje::cambiar_config_de_lista)));
  CHECK(es_pedido(numero(TipoMensaje::pedir_config_de_red)));
  CHECK(es_pedido(numero(TipoMensaje::cambiar_config_de_red)));
}

TEST_CASE("ConfigDeListaNoEsPedido") {
  CHECK(numero(TipoMensaje::config_de_lista) == 125);
  CHECK_FALSE(es_pedido(numero(TipoMensaje::config_de_lista)));
  CHECK_FALSE(es_pedido(numero(TipoMensaje::directorio_negado)));
  CHECK_FALSE(es_pedido(126));
}
