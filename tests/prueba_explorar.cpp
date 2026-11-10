#include <doctest/doctest.h>

#include "client/ui/explorar.h"

TEST_CASE("Explorar: el pedido arranca sin volver") {
  ventrik::ui::PedidoExplorar pedido;
  CHECK_FALSE(pedido.volver);
}
