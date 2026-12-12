#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include <doctest/doctest.h>

#include "client/ui/explorar.h"

using ventrik::ui::PantallaExplorar;
using ventrik::ui::PedidoExplorar;
using ventrik::ui::PestanaExplorar;
using ventrik::ui::PublicosEnPantalla;

static_assert(std::is_same_v<std::underlying_type_t<PestanaExplorar>, std::uint8_t>);
static_assert(static_cast<int>(PestanaExplorar::publicos) == 0);
static_assert(static_cast<int>(PestanaExplorar::red_local) == 1);
static_assert(static_cast<int>(PestanaExplorar::guardados) == 2);
static_assert(std::is_same_v<decltype(PublicosEnPantalla::estado), ventrik::cliente::EstadoPublicos>);
static_assert(std::is_same_v<decltype(PublicosEnPantalla::directorios), std::vector<std::string>>);
static_assert(std::is_same_v<decltype(PublicosEnPantalla::directorio), std::size_t>);
static_assert(std::is_same_v<decltype(PublicosEnPantalla::con_oficial), bool>);
static_assert(std::is_same_v<decltype(PublicosEnPantalla::filtro), ventrik::cliente::Filtro>);
static_assert(std::is_same_v<decltype(PublicosEnPantalla::texto), std::array<char, 65>>);
static_assert(std::is_same_v<decltype(PublicosEnPantalla::paises), std::vector<ventrik::cliente::Pais>>);
static_assert(std::is_same_v<decltype(PublicosEnPantalla::buscables), std::vector<ventrik::cliente::FichaBuscable>>);
static_assert(std::is_same_v<decltype(PublicosEnPantalla::filas), std::vector<ventrik::cliente::FilaPublica>>);
static_assert(std::is_same_v<decltype(PublicosEnPantalla::rehacer), bool>);
static_assert(std::is_same_v<decltype(PublicosEnPantalla::elegida), std::optional<std::size_t>>);
static_assert(std::is_same_v<decltype(PublicosEnPantalla::ahora_ms), std::uint64_t>);
static_assert(std::is_same_v<decltype(PantallaExplorar::pestana), PestanaExplorar>);
static_assert(std::is_same_v<decltype(PantallaExplorar::publicos), PublicosEnPantalla>);
static_assert(std::is_same_v<decltype(PantallaExplorar::guardados), const std::vector<ventrik::cliente::ServidorGuardado>*>);
static_assert(std::is_same_v<decltype(PantallaExplorar::nombre_valido), bool>);
static_assert(std::is_same_v<decltype(PedidoExplorar::pestana), std::optional<PestanaExplorar>>);
static_assert(std::is_same_v<decltype(PedidoExplorar::directorio), std::optional<std::size_t>>);
static_assert(std::is_same_v<decltype(PedidoExplorar::elegir), std::optional<std::size_t>>);
static_assert(std::is_same_v<decltype(PedidoExplorar::conectar_ficha), std::optional<std::size_t>>);
static_assert(std::is_same_v<decltype(PedidoExplorar::estrella), std::optional<std::size_t>>);
static_assert(std::is_same_v<decltype(PedidoExplorar::conectar_guardado), std::optional<std::size_t>>);
static_assert(std::is_same_v<decltype(PedidoExplorar::bajar_de_nuevo), bool>);
static_assert(std::is_same_v<decltype(PedidoExplorar::relays_visibles), std::vector<ventrik::protocolo::RelayDeFicha>>);
static_assert(std::is_same_v<decltype(&ventrik::ui::dibujar_explorar), PedidoExplorar (*)(PantallaExplorar&)>);
static_assert(std::is_same_v<decltype(&ventrik::ui::dibujar_publicos),
                             void (*)(PantallaExplorar&, PedidoExplorar&, ImVec2, ImVec2)>);
static_assert(std::is_same_v<decltype(&ventrik::ui::dibujar_filas),
                             void (*)(PantallaExplorar&, PedidoExplorar&, ImVec2, ImVec2)>);
static_assert(std::is_same_v<decltype(&ventrik::ui::dibujar_detalle),
                             void (*)(PantallaExplorar&, PedidoExplorar&, ImVec2, ImVec2)>);
static_assert(std::is_same_v<decltype(&ventrik::ui::dibujar_guardados),
                             void (*)(PantallaExplorar&, PedidoExplorar&, ImVec2, ImVec2)>);
static_assert(std::is_same_v<decltype(&ventrik::ui::recibir_publicos),
                             void (*)(PublicosEnPantalla&, ventrik::cliente::EstadoPublicos,
                                      const std::vector<ventrik::cliente::ServidorGuardado>&)>);

TEST_CASE("CabeceraExplorar") {
  const PantallaExplorar pantalla;
  CHECK(pantalla.pestana == PestanaExplorar::red_local);
  CHECK(pantalla.guardados == nullptr);
  CHECK(pantalla.nombre_valido);
  CHECK(pantalla.publicos.rehacer);
  CHECK(pantalla.publicos.directorio == 0);
  CHECK_FALSE(pantalla.publicos.elegida.has_value());
  const PedidoExplorar pedido;
  CHECK_FALSE(pedido.pestana.has_value());
  CHECK_FALSE(pedido.directorio.has_value());
  CHECK_FALSE(pedido.elegir.has_value());
  CHECK_FALSE(pedido.conectar_ficha.has_value());
  CHECK_FALSE(pedido.estrella.has_value());
  CHECK_FALSE(pedido.conectar_guardado.has_value());
  CHECK_FALSE(pedido.bajar_de_nuevo);
  CHECK(pedido.relays_visibles.empty());
}
