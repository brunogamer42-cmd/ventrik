#include <ostream>
#include <cstdint>
#include <vector>

#include <gsl/gsl>

#include <doctest/doctest.h>

#include "client/envio_de_reportes.h"
#include "common/protocol/bytes.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/directorio_reportes.h"
#include "common/protocol/pedidos.h"

namespace {

namespace protocolo = ventrik::protocolo;
using ventrik::cliente::FinDelBuzon;
using ventrik::cliente::PasoDelBuzon;
using ventrik::cliente::ResultadoDelBuzon;
using ventrik::cliente::VueltaDelBuzon;
using protocolo::DirectorioEstadoDeReportes;
using protocolo::DirectorioNegado;
using protocolo::DirectorioReporteRecibido;
using protocolo::Marco;
using protocolo::MotivoDirectorio;
using protocolo::RelayDesafio;
using protocolo::TipoMensaje;

template <typename Mensaje>
Marco marco_de(const Mensaje& mensaje) {
  std::vector<std::uint8_t> bytes;
  REQUIRE(protocolo::armar_mensaje(mensaje, bytes));
  protocolo::Ensamblador ensamblador;
  gsl::span<const std::uint8_t> datos(bytes);
  auto marco = ensamblador.siguiente(datos);
  REQUIRE(marco.has_value());
  return *marco;
}

Marco marco_sin_cuerpo(TipoMensaje tipo) {
  Marco marco;
  marco.tipo = static_cast<std::uint16_t>(tipo);
  return marco;
}

Marco marco_desafio(std::uint8_t dificultad) {
  RelayDesafio desafio;
  desafio.desafio[0] = 7;
  desafio.dificultad = dificultad;
  return marco_de(desafio);
}

Marco marco_negado(MotivoDirectorio motivo, std::uint32_t segundos) {
  DirectorioNegado negado;
  negado.pedido = TipoMensaje::directorio_mandar_reporte;
  negado.motivo = motivo;
  negado.segundos_de_espera = segundos;
  return marco_de(negado);
}

VueltaDelBuzon vuelta_con_desafio(bool consulta) {
  VueltaDelBuzon vuelta;
  vuelta.consulta = consulta;
  REQUIRE(atender_marco_del_buzon(vuelta, marco_desafio(4)) == PasoDelBuzon::pedir);
  return vuelta;
}

}

TEST_CASE("DesafioDosVecesCorta") {
  VueltaDelBuzon vuelta;
  CHECK(atender_marco_del_buzon(vuelta, marco_desafio(4)) == PasoDelBuzon::pedir);
  REQUIRE(vuelta.desafio.has_value());
  CHECK(vuelta.desafio->dificultad == 4);
  CHECK(vuelta.desafio->desafio[0] == 7);
  CHECK_FALSE(vuelta.fin.has_value());
  CHECK(atender_marco_del_buzon(vuelta, marco_desafio(4)) == PasoDelBuzon::terminar);
  REQUIRE(vuelta.fin.has_value());
  CHECK(vuelta.fin->resultado == ResultadoDelBuzon::cortado);
}

TEST_CASE("DesafioRotoCorta") {
  VueltaDelBuzon vuelta;
  Marco roto = marco_desafio(4);
  roto.cuerpo.resize(5);
  CHECK(atender_marco_del_buzon(vuelta, roto) == PasoDelBuzon::terminar);
  REQUIRE(vuelta.fin.has_value());
  CHECK(vuelta.fin->resultado == ResultadoDelBuzon::cortado);
  CHECK_FALSE(vuelta.desafio.has_value());
}

TEST_CASE("DificultadAltaEsDificil") {
  VueltaDelBuzon alta;
  CHECK(atender_marco_del_buzon(alta, marco_desafio(21)) == PasoDelBuzon::terminar);
  REQUIRE(alta.fin.has_value());
  CHECK(alta.fin->resultado == ResultadoDelBuzon::dificil);
  CHECK_FALSE(alta.desafio.has_value());

  VueltaDelBuzon tope;
  CHECK(atender_marco_del_buzon(tope, marco_desafio(20)) == PasoDelBuzon::pedir);
  CHECK(tope.desafio.has_value());
  CHECK_FALSE(tope.fin.has_value());

  VueltaDelBuzon cero;
  CHECK(atender_marco_del_buzon(cero, marco_desafio(0)) == PasoDelBuzon::pedir);
}

TEST_CASE("RecibidoSinDesafioCorta") {
  DirectorioReporteRecibido recibido;
  recibido.numero = 42;
  VueltaDelBuzon vuelta;
  CHECK(atender_marco_del_buzon(vuelta, marco_de(recibido)) == PasoDelBuzon::terminar);
  REQUIRE(vuelta.fin.has_value());
  CHECK(vuelta.fin->resultado == ResultadoDelBuzon::cortado);

  auto con_desafio = vuelta_con_desafio(false);
  CHECK(atender_marco_del_buzon(con_desafio, marco_de(recibido)) == PasoDelBuzon::terminar);
  REQUIRE(con_desafio.fin.has_value());
  CHECK(con_desafio.fin->resultado == ResultadoDelBuzon::listo);
  CHECK(con_desafio.fin->numero == 42);
}

TEST_CASE("RecibidoEnConsultaCorta") {
  DirectorioReporteRecibido recibido;
  recibido.numero = 42;
  auto vuelta = vuelta_con_desafio(true);
  CHECK(atender_marco_del_buzon(vuelta, marco_de(recibido)) == PasoDelBuzon::terminar);
  REQUIRE(vuelta.fin.has_value());
  CHECK(vuelta.fin->resultado == ResultadoDelBuzon::cortado);
  CHECK(vuelta.fin->numero == 0);
}

TEST_CASE("EstadosEnReporteCorta") {
  DirectorioEstadoDeReportes estados;
  protocolo::EstadoDeUnReporte uno;
  uno.numero = 9;
  uno.tipo = 1;
  uno.estado = protocolo::EstadoDeReporte::visto;
  estados.reportes.push_back(uno);

  auto mandando = vuelta_con_desafio(false);
  CHECK(atender_marco_del_buzon(mandando, marco_de(estados)) == PasoDelBuzon::terminar);
  REQUIRE(mandando.fin.has_value());
  CHECK(mandando.fin->resultado == ResultadoDelBuzon::cortado);
  CHECK(mandando.fin->estados.empty());

  VueltaDelBuzon sin_desafio;
  sin_desafio.consulta = true;
  CHECK(atender_marco_del_buzon(sin_desafio, marco_de(estados)) == PasoDelBuzon::terminar);
  REQUIRE(sin_desafio.fin.has_value());
  CHECK(sin_desafio.fin->resultado == ResultadoDelBuzon::cortado);

  auto consultando = vuelta_con_desafio(true);
  CHECK(atender_marco_del_buzon(consultando, marco_de(estados)) == PasoDelBuzon::terminar);
  REQUIRE(consultando.fin.has_value());
  CHECK(consultando.fin->resultado == ResultadoDelBuzon::listo);
  CHECK(consultando.fin->numero == 0);
  REQUIRE(consultando.fin->estados.size() == 1);
  CHECK(consultando.fin->estados[0].numero == 9);
  CHECK(consultando.fin->estados[0].estado == protocolo::EstadoDeReporte::visto);
}

TEST_CASE("NegadoBuzonLlenoEsLleno") {
  auto vuelta = vuelta_con_desafio(false);
  CHECK(atender_marco_del_buzon(vuelta, marco_negado(MotivoDirectorio::buzon_lleno, 3600)) == PasoDelBuzon::terminar);
  REQUIRE(vuelta.fin.has_value());
  CHECK(vuelta.fin->resultado == ResultadoDelBuzon::lleno);
  CHECK(vuelta.fin->segundos == 3600);
}

TEST_CASE("NegadoDemasiadoRapidoLlevaLaEspera") {
  auto vuelta = vuelta_con_desafio(false);
  CHECK(atender_marco_del_buzon(vuelta, marco_negado(MotivoDirectorio::demasiado_rapido, 90)) == PasoDelBuzon::terminar);
  REQUIRE(vuelta.fin.has_value());
  CHECK(vuelta.fin->resultado == ResultadoDelBuzon::demasiado_rapido);
  CHECK(vuelta.fin->segundos == 90);

  VueltaDelBuzon desde_la_red;
  CHECK(atender_marco_del_buzon(desde_la_red, marco_negado(MotivoDirectorio::demasiados_desde_tu_red, 30)) == PasoDelBuzon::terminar);
  REQUIRE(desde_la_red.fin.has_value());
  CHECK(desde_la_red.fin->resultado == ResultadoDelBuzon::demasiado_rapido);
  CHECK(desde_la_red.fin->segundos == 30);
}

TEST_CASE("NegadoNoPermitidoEsSinBuzon") {
  auto vuelta = vuelta_con_desafio(false);
  CHECK(atender_marco_del_buzon(vuelta, marco_negado(MotivoDirectorio::no_permitido, 0)) == PasoDelBuzon::terminar);
  REQUIRE(vuelta.fin.has_value());
  CHECK(vuelta.fin->resultado == ResultadoDelBuzon::sin_buzon);
}

TEST_CASE("NegadoOtroMotivoEsRechazado") {
  auto vuelta = vuelta_con_desafio(false);
  CHECK(atender_marco_del_buzon(vuelta, marco_negado(MotivoDirectorio::prueba_de_trabajo, 0)) == PasoDelBuzon::terminar);
  REQUIRE(vuelta.fin.has_value());
  CHECK(vuelta.fin->resultado == ResultadoDelBuzon::rechazado);

  VueltaDelBuzon roto;
  Marco marco = marco_negado(MotivoDirectorio::buzon_lleno, 1);
  marco.cuerpo.clear();
  CHECK(atender_marco_del_buzon(roto, marco) == PasoDelBuzon::terminar);
  REQUIRE(roto.fin.has_value());
  CHECK(roto.fin->resultado == ResultadoDelBuzon::cortado);
}

TEST_CASE("NoEstaEnConsultaEsListoVacio") {
  auto consultando = vuelta_con_desafio(true);
  CHECK(atender_marco_del_buzon(consultando, marco_negado(MotivoDirectorio::no_esta, 0)) == PasoDelBuzon::terminar);
  REQUIRE(consultando.fin.has_value());
  CHECK(consultando.fin->resultado == ResultadoDelBuzon::listo);
  CHECK(consultando.fin->estados.empty());

  auto mandando = vuelta_con_desafio(false);
  CHECK(atender_marco_del_buzon(mandando, marco_negado(MotivoDirectorio::no_esta, 0)) == PasoDelBuzon::terminar);
  REQUIRE(mandando.fin.has_value());
  CHECK(mandando.fin->resultado == ResultadoDelBuzon::rechazado);
}

TEST_CASE("PingSigue") {
  auto vuelta = vuelta_con_desafio(false);
  CHECK(atender_marco_del_buzon(vuelta, marco_sin_cuerpo(TipoMensaje::ping)) == PasoDelBuzon::seguir);
  CHECK(atender_marco_del_buzon(vuelta, marco_sin_cuerpo(TipoMensaje::pong)) == PasoDelBuzon::seguir);
  CHECK_FALSE(vuelta.fin.has_value());
  CHECK(vuelta.desafio.has_value());
}

TEST_CASE("BienvenidaSigue") {
  protocolo::Bienvenida bienvenida;
  bienvenida.protocolo = 12;
  protocolo::Escritor escritor;
  escribir(escritor, bienvenida);
  Marco marco;
  marco.tipo = static_cast<std::uint16_t>(TipoMensaje::bienvenida);
  marco.cuerpo = escritor.datos();

  VueltaDelBuzon vuelta;
  CHECK(atender_marco_del_buzon(vuelta, marco) == PasoDelBuzon::seguir);
  CHECK_FALSE(vuelta.fin.has_value());

  marco.cuerpo.resize(1);
  VueltaDelBuzon rota;
  CHECK(atender_marco_del_buzon(rota, marco) == PasoDelBuzon::terminar);
  REQUIRE(rota.fin.has_value());
  CHECK(rota.fin->resultado == ResultadoDelBuzon::cortado);
}

TEST_CASE("RechazoEsSinBuzon") {
  protocolo::Rechazo rechazo;
  protocolo::Escritor escritor;
  escribir(escritor, rechazo);
  Marco marco;
  marco.tipo = static_cast<std::uint16_t>(TipoMensaje::rechazo);
  marco.cuerpo = escritor.datos();

  VueltaDelBuzon vuelta;
  CHECK(atender_marco_del_buzon(vuelta, marco) == PasoDelBuzon::terminar);
  REQUIRE(vuelta.fin.has_value());
  CHECK(vuelta.fin->resultado == ResultadoDelBuzon::sin_buzon);
}

TEST_CASE("OtroMensajeCorta") {
  auto vuelta = vuelta_con_desafio(false);
  CHECK(atender_marco_del_buzon(vuelta, marco_sin_cuerpo(TipoMensaje::presentarse)) == PasoDelBuzon::terminar);
  REQUIRE(vuelta.fin.has_value());
  CHECK(vuelta.fin->resultado == ResultadoDelBuzon::cortado);
}
