#include <ostream>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <type_traits>
#include <vector>

#include <doctest/doctest.h>

#include "client/ui/reportar.h"

using ventrik::ui::PantallaReportar;
using ventrik::ui::PedidoReportar;
using ventrik::ui::Reportar;
using ventrik::ui::VistaDeReportar;

static_assert(std::is_same_v<std::underlying_type_t<VistaDeReportar>, std::uint8_t>);
static_assert(static_cast<int>(VistaDeReportar::nuevo) == 0);
static_assert(static_cast<int>(VistaDeReportar::mios) == 1);
static_assert(std::is_same_v<decltype(PantallaReportar::que_paso),
                             std::array<char, ventrik::cliente::kMaximoQuePaso + 1>>);
static_assert(std::is_same_v<decltype(PantallaReportar::haciendo),
                             std::array<char, ventrik::cliente::kMaximoHaciendo + 1>>);
static_assert(std::is_same_v<decltype(PantallaReportar::contacto),
                             std::array<char, ventrik::protocolo::kMaximoBytesContacto + 1>>);
static_assert(std::is_same_v<decltype(PantallaReportar::mios), std::vector<ventrik::cliente::ReporteGuardado>>);
static_assert(std::is_same_v<decltype(PantallaReportar::frecuencia), ventrik::cliente::Frecuencia>);
static_assert(std::is_same_v<decltype(PantallaReportar::tipo), ventrik::protocolo::TipoDeReporte>);
static_assert(std::is_same_v<decltype(&ventrik::ui::dibujar_reportar), PedidoReportar (*)(PantallaReportar&)>);
static_assert(std::is_same_v<decltype(&ventrik::ui::dibujar_mios), PedidoReportar (*)(PantallaReportar&)>);
static_assert(std::is_same_v<decltype(&ventrik::ui::formulario_de),
                             ventrik::cliente::FormularioDeReporte (*)(const PantallaReportar&)>);
static_assert(!std::is_copy_constructible_v<Reportar>);
static_assert(!std::is_copy_assignable_v<Reportar>);
static_assert(std::is_constructible_v<Reportar, std::wstring, std::function<void()>>);
static_assert(std::is_same_v<decltype(&Reportar::abrir),
                             void (Reportar::*)(ventrik::Idioma, bool, std::vector<std::string>)>);
static_assert(std::is_same_v<decltype(&Reportar::atender), bool (Reportar::*)(const std::vector<ventrik::protocolo::RelayConocido>&)>);
static_assert(std::is_same_v<decltype(&Reportar::dibujar), void (Reportar::*)()>);
static_assert(std::is_same_v<decltype(&Reportar::abierta), bool (Reportar::*)() const>);
static_assert(std::is_same_v<decltype(&Reportar::ofrecer), bool (Reportar::*)() const>);
static_assert(std::is_same_v<decltype(&Reportar::cerrar_bien), void (Reportar::*)()>);
static_assert(std::is_same_v<decltype(&Reportar::parar), void (Reportar::*)()>);
static_assert(std::is_same_v<decltype(&Reportar::olvidar_el_cierre), void (Reportar::*)()>);

TEST_CASE("CabeceraReportar") {
  const PantallaReportar pantalla{};
  CHECK(pantalla.vista == VistaDeReportar::nuevo);
  CHECK(pantalla.tipo == ventrik::protocolo::TipoDeReporte::algo_anda_mal);
  CHECK(pantalla.frecuencia == ventrik::cliente::Frecuencia::a_veces);
  CHECK(pantalla.datos);
  CHECK_FALSE(pantalla.despues_de_un_cierre);
  CHECK_FALSE(pantalla.ver_previa);
  CHECK_FALSE(pantalla.consultando);
  CHECK_FALSE(pantalla.sin_respuesta);
  CHECK(pantalla.previa.empty());
  CHECK(pantalla.aviso.empty());
  CHECK(pantalla.mios.empty());
  CHECK(pantalla.que_paso[0] == '\0');
  CHECK(pantalla.contacto[0] == '\0');

  const PedidoReportar pedido{};
  CHECK_FALSE(pedido.cerrar);
  CHECK_FALSE(pedido.enviar);
  CHECK_FALSE(pedido.copiar);
  CHECK_FALSE(pedido.ver_previa);
  CHECK_FALSE(pedido.cambio);
  CHECK_FALSE(pedido.mios);
  CHECK_FALSE(pedido.volver_a_nuevo);
}
