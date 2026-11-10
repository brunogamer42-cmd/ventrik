#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

#include <doctest/doctest.h>

#include "client/avisos.h"
#include "client/conexion.h"
#include "client/horas.h"
#include "client/sesion.h"
#include "common/protocol/bytes.h"
#include "common/protocol/marcos.h"
#include "common/protocol/pedidos.h"
#include "common/textos.h"

namespace {
using ventrik::Clave;
using ventrik::cliente::EstadoConexion;
using ventrik::protocolo::MotivoNegado;
using ventrik::protocolo::MotivoPresentacion;
using ventrik::protocolo::Seguridad;

EstadoConexion estado_por(MotivoPresentacion motivo) {
  ventrik::protocolo::Escritor escritor;
  ventrik::protocolo::escribir(escritor, ventrik::protocolo::PresentacionRechazada{motivo, 0});
  REQUIRE(escritor.ok());
  ventrik::protocolo::Marco marco;
  marco.tipo = static_cast<std::uint16_t>(ventrik::protocolo::TipoMensaje::presentacion_rechazada);
  marco.cuerpo = escritor.datos();
  ventrik::cliente::ResultadoConexion resultado;
  ventrik::cliente::interpretar_presentacion(marco, resultado);
  return resultado.estado;
}

const std::vector<std::tuple<MotivoPresentacion, EstadoConexion, Clave>>& por_invitacion() {
  static const std::vector<std::tuple<MotivoPresentacion, EstadoConexion, Clave>> lista = {
      {MotivoPresentacion::invitacion_invalida, EstadoConexion::invitacion_invalida, Clave::conectar_invitacion_invalida},
      {MotivoPresentacion::invitacion_vencida, EstadoConexion::invitacion_vencida, Clave::conectar_invitacion_vencida},
      {MotivoPresentacion::invitacion_gastada, EstadoConexion::invitacion_gastada, Clave::conectar_invitacion_gastada},
      {MotivoPresentacion::solo_con_invitacion, EstadoConexion::solo_con_invitacion,
       Clave::conectar_solo_con_invitacion}};
  return lista;
}
}

TEST_CASE("Motivos nuevos: el rechazo de la presentacion por invitacion da su estado") {
  for (const auto& [motivo, estado, clave] : por_invitacion()) {
    CAPTURE(static_cast<int>(motivo));
    CHECK(estado_por(motivo) == estado);
  }
  CHECK(estado_por(MotivoPresentacion::llave_clonada) == EstadoConexion::llave_clonada);
  CHECK(estado_por(MotivoPresentacion::codigo_usado) == EstadoConexion::segundo_paso_usado);
}

TEST_CASE("Motivos nuevos: cada estado de invitacion se explica con su texto") {
  for (const char* codigo : {"es", "en"}) {
    const ventrik::Idioma idioma = ventrik::elegir_idioma(codigo);
    const std::string interno(ventrik::texto(idioma, Clave::conectar_error_interno));
    for (const auto& [motivo, estado, clave] : por_invitacion()) {
      CAPTURE(static_cast<int>(motivo));
      ventrik::cliente::IntentoDeConexion intento;
      intento.estado = estado;
      const std::string explicado = ventrik::cliente::explicar(idioma, intento);
      CHECK(explicado == std::string(ventrik::texto(idioma, clave)));
      CHECK(explicado != interno);
    }
  }
}

TEST_CASE("Motivos nuevos: los negados 22 a 27 tienen su texto") {
  const std::vector<std::pair<MotivoNegado, Clave>> nuevos = {
      {MotivoNegado::invitacion_invalida, Clave::negado_invitacion_invalida},
      {MotivoNegado::invitacion_vencida, Clave::negado_invitacion_vencida},
      {MotivoNegado::invitacion_gastada, Clave::negado_invitacion_gastada},
      {MotivoNegado::solo_con_invitacion, Clave::negado_solo_con_invitacion},
      {MotivoNegado::demasiadas_invitaciones, Clave::negado_demasiadas_invitaciones},
      {MotivoNegado::relay_lleno, Clave::negado_relay_lleno}};
  for (const char* codigo : {"es", "en"}) {
    const ventrik::Idioma idioma = ventrik::elegir_idioma(codigo);
    for (const auto& [motivo, clave] : nuevos) {
      CAPTURE(static_cast<int>(motivo));
      CHECK(ventrik::cliente::explicar(idioma, motivo) == std::string(ventrik::texto(idioma, clave)));
    }
    CHECK(ventrik::cliente::explicar(idioma, MotivoNegado::demasiado_lento) ==
          std::string(ventrik::texto(idioma, Clave::negado_demasiado_lento)));
    CHECK(ventrik::cliente::explicar(idioma, static_cast<MotivoNegado>(28)) ==
          ventrik::cliente::explicar(idioma, MotivoNegado::sin_permiso));
  }
}

TEST_CASE("Motivos nuevos: un Negado con motivo 27 se lee y uno con 28 no") {
  using ventrik::protocolo::leer_mensaje;
  using ventrik::protocolo::Negado;
  const auto relay = leer_mensaje<Negado>(std::vector<std::uint8_t>{14, 0, 27});
  REQUIRE(relay);
  CHECK(relay->motivo == MotivoNegado::relay_lleno);
  const auto invitacion = leer_mensaje<Negado>(std::vector<std::uint8_t>{14, 0, 22});
  REQUIRE(invitacion);
  CHECK(invitacion->motivo == MotivoNegado::invitacion_invalida);
  CHECK_FALSE(leer_mensaje<Negado>(std::vector<std::uint8_t>{14, 0, 28}));
  CHECK(ventrik::protocolo::kUltimoMotivoNegado == MotivoNegado::relay_lleno);
}

TEST_CASE("Motivos nuevos: los avisos de seguridad 15 a 17 tienen su texto") {
  constexpr std::uint64_t kHora = 1761234567890;
  for (const char* codigo : {"es", "en"}) {
    const ventrik::Idioma idioma = ventrik::elegir_idioma(codigo);
    const std::string cuando = ventrik::cliente::fecha_y_hora_local(kHora);
    const auto aviso = [&](Seguridad tipo) {
      return ventrik::cliente::explicar(idioma, ventrik::protocolo::AvisoDeSeguridad{tipo, kHora, "Sofi", "x"});
    };
    CHECK(aviso(Seguridad::invitacion_creada) ==
          ventrik::con_datos(ventrik::texto(idioma, Clave::seguridad_aviso_invitacion_creada), {"Sofi", cuando}));
    CHECK(aviso(Seguridad::invitacion_anulada) ==
          ventrik::con_datos(ventrik::texto(idioma, Clave::seguridad_aviso_invitacion_anulada), {"Sofi", cuando}));
    CHECK(aviso(Seguridad::codigos_invalidos) ==
          ventrik::con_datos(ventrik::texto(idioma, Clave::seguridad_aviso_codigos_invalidos), {cuando}));
    const std::string otro = ventrik::con_datos(ventrik::texto(idioma, Clave::seguridad_aviso_otro), {cuando});
    CHECK(aviso(Seguridad::invitacion_creada) != otro);
    CHECK(aviso(Seguridad::codigos_invalidos) != otro);
  }
}
