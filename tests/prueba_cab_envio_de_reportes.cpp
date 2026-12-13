#include <ostream>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <type_traits>

#include <doctest/doctest.h>

#include "client/envio_de_reportes.h"

using ventrik::cliente::BuzonEnCurso;
using ventrik::cliente::PasoDelBuzon;
using ventrik::cliente::PedidoAlBuzon;
using ventrik::cliente::VueltaDelBuzon;

static_assert(ventrik::cliente::kPlazoDelBuzon == std::chrono::milliseconds(60000));
static_assert(ventrik::cliente::kMaximoRespuestaDelBuzon == 4096);
static_assert(std::is_same_v<std::underlying_type_t<PasoDelBuzon>, std::uint8_t>);
static_assert(static_cast<int>(PasoDelBuzon::seguir) == 0);
static_assert(static_cast<int>(PasoDelBuzon::pedir) == 1);
static_assert(static_cast<int>(PasoDelBuzon::terminar) == 2);
static_assert(std::is_same_v<decltype(VueltaDelBuzon::consulta), bool>);
static_assert(std::is_same_v<decltype(VueltaDelBuzon::desafio), std::optional<ventrik::protocolo::RelayDesafio>>);
static_assert(std::is_same_v<decltype(VueltaDelBuzon::fin), std::optional<ventrik::cliente::FinDelBuzon>>);
static_assert(std::is_same_v<decltype(PedidoAlBuzon::reporte), std::optional<ventrik::protocolo::DirectorioMandarReporte>>);
static_assert(std::is_same_v<decltype(PedidoAlBuzon::consulta),
                             std::optional<ventrik::protocolo::DirectorioConsultarReportes>>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::atender_marco_del_buzon),
                             PasoDelBuzon (*)(VueltaDelBuzon&, const ventrik::protocolo::Marco&)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::hablar_con_el_buzon),
                             ventrik::cliente::FinDelBuzon (*)(const ventrik::protocolo::RelayConocido&, PedidoAlBuzon,
                                                               const ventrik::red::Socket*, const std::atomic<bool>&)>);
static_assert(!std::is_copy_constructible_v<BuzonEnCurso>);
static_assert(!std::is_copy_assignable_v<BuzonEnCurso>);
static_assert(std::is_constructible_v<BuzonEnCurso, std::function<void()>>);
static_assert(std::is_same_v<decltype(&BuzonEnCurso::empezar),
                             bool (BuzonEnCurso::*)(ventrik::protocolo::RelayConocido, PedidoAlBuzon)>);
static_assert(std::is_same_v<decltype(&BuzonEnCurso::resultado),
                             std::optional<ventrik::cliente::FinDelBuzon> (BuzonEnCurso::*)()>);

TEST_CASE("CabeceraEnvioDeReportes") {
  const VueltaDelBuzon vuelta;
  CHECK_FALSE(vuelta.consulta);
  CHECK_FALSE(vuelta.desafio.has_value());
  CHECK_FALSE(vuelta.fin.has_value());
  const PedidoAlBuzon pedido;
  CHECK_FALSE(pedido.reporte.has_value());
  CHECK_FALSE(pedido.consulta.has_value());
  CHECK(ventrik::cliente::kPlazoDelBuzon.count() == 60000);
  CHECK(ventrik::cliente::kMaximoRespuestaDelBuzon == 4096);
}
