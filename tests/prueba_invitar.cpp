#include <cstdint>
#include <vector>

#include "client/ui/invitar.h"
#include <doctest/doctest.h>

using ventrik::protocolo::kUsosDeInvitacion;
using ventrik::protocolo::kVencimientosDeInvitacion;
using ventrik::protocolo::OpcionesDeInvitacion;
namespace ui = ventrik::ui;

TEST_CASE("Invitar gente: con la opción del nivel no se ofrece \"nunca\" ni usos distintos de 1") {
  CHECK(ui::vencimientos_que_se_ofrecen(false).size() == kVencimientosDeInvitacion.size());
  CHECK(ui::usos_que_se_ofrecen(false).size() == kUsosDeInvitacion.size());
  const auto vencimientos = ui::vencimientos_que_se_ofrecen(true);
  CHECK(vencimientos.size() == kVencimientosDeInvitacion.size() - 1);
  for (const auto vence : vencimientos) {
    CHECK(kVencimientosDeInvitacion[vence] != 0);
  }
  const auto usos = ui::usos_que_se_ofrecen(true);
  REQUIRE(usos.size() == 1);
  CHECK(kUsosDeInvitacion[usos[0]] == 1);
}

TEST_CASE("Invitar gente: las opciones para crear respetan el nivel y lo elegido") {
  ui::PantallaInvitar pantalla;
  pantalla.opciones.vence = 2;
  pantalla.opciones.usos = 3;
  pantalla.opciones.sin_contrasena = true;
  pantalla.opciones.temporal = true;
  auto opciones = ui::opciones_para_crear(pantalla, false);
  CHECK(opciones.vence == 2);
  CHECK(opciones.usos == 3);
  CHECK(opciones.sin_contrasena);
  CHECK(opciones.temporal);
  CHECK_FALSE(opciones.un_solo_uso);
  opciones = ui::opciones_para_crear(pantalla, true);
  CHECK(opciones.un_solo_uso);
  CHECK(kUsosDeInvitacion[opciones.usos] == 1);
  CHECK(opciones.vence == 2);
  pantalla.solo_un_uso = true;
  pantalla.opciones.vence = 6;
  pantalla.opciones.usos = 0;
  opciones = ui::opciones_para_crear(pantalla, false);
  CHECK(kVencimientosDeInvitacion[opciones.vence] != 0);
  CHECK(kUsosDeInvitacion[opciones.usos] == 1);
  pantalla.solo_un_uso = false;
  pantalla.opciones.vence = 200;
  pantalla.opciones.usos = 77;
  opciones = ui::opciones_para_crear(pantalla, false);
  CHECK(ventrik::protocolo::es_opciones_de_invitacion_validas(opciones));
}

TEST_CASE("Invitar gente: olvidar la invitación a la vista la borra") {
  ui::PantallaInvitar pantalla;
  pantalla.vista = ui::InvitacionALaVista{7, "ventrik://invitar/abc", "ventrik://K7Q2-XPLM", "K7Q2-XPLM", "", {}};
  pantalla.copiado = true;
  pantalla.copiado_completo = true;
  ui::olvidar_invitacion(pantalla);
  CHECK_FALSE(pantalla.vista);
  CHECK_FALSE(pantalla.copiado);
  CHECK_FALSE(pantalla.copiado_completo);
  ui::olvidar_invitacion(pantalla);
  CHECK_FALSE(pantalla.vista);
}

TEST_CASE("Invitar gente: solo se puede anular una invitación que sigue andando") {
  ventrik::protocolo::InvitacionInfo info;
  CHECK(ui::se_puede_anular(info, 1000));
  info.anulada = true;
  CHECK_FALSE(ui::se_puede_anular(info, 1000));
  info.anulada = false;
  info.vence_ms = 1000;
  CHECK_FALSE(ui::se_puede_anular(info, 1000));
  CHECK(ui::se_puede_anular(info, 999));
  info.vence_ms = 0;
  info.usos_maximos = 3;
  info.usos = 3;
  CHECK_FALSE(ui::se_puede_anular(info, 1000));
  info.usos = 2;
  CHECK(ui::se_puede_anular(info, 1000));
  info.usos_maximos = 0;
  info.usos = 500;
  CHECK(ui::se_puede_anular(info, 1000));
}

TEST_CASE("Invitar gente: con invitaciones de un solo uso, recordar no pisa usos ni vence") {
  OpcionesDeInvitacion guardadas;
  guardadas.vence = static_cast<std::uint8_t>(kVencimientosDeInvitacion.size() - 1);
  guardadas.usos = static_cast<std::uint8_t>(kUsosDeInvitacion.size() - 1);
  ui::PantallaInvitar pantalla;
  pantalla.solo_un_uso = true;
  pantalla.opciones = ui::opciones_para_crear(pantalla, false);
  pantalla.opciones.sin_contrasena = true;
  const auto recordadas = ui::opciones_para_recordar(pantalla, guardadas);
  CHECK(recordadas.vence == guardadas.vence);
  CHECK(recordadas.usos == guardadas.usos);
  CHECK(recordadas.sin_contrasena);
  pantalla.solo_un_uso = false;
  pantalla.opciones.usos = 0;
  CHECK(ui::opciones_para_recordar(pantalla, guardadas).usos == 0);
}
