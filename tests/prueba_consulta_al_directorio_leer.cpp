#include <cstdint>
#include <initializer_list>
#include <vector>

#include "common/protocol/directorio.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/marcos.h"
#include "common/protocol/mensajes.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/relay.h"
#include "directorio_mensajes_de_prueba.h"
#include "server/anotaciones.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::servidor;
using Que = LeidoDelDirectorio::Que;
using protocolo::EstadoDeLista;
using protocolo::TipoMensaje;

namespace {
template <typename T>
protocolo::Marco marco_de(TipoMensaje tipo, const T& mensaje) {
  protocolo::Marco marco;
  marco.tipo = static_cast<std::uint16_t>(tipo);
  marco.cuerpo = directorio_de_prueba::cuerpo_de(mensaje);
  return marco;
}

protocolo::Marco desafio_con(std::uint8_t dificultad) {
  protocolo::RelayDesafio desafio;
  desafio.desafio[0] = 9;
  desafio.dificultad = dificultad;
  return marco_de(TipoMensaje::relay_desafio, desafio);
}

protocolo::Marco anotado_con(protocolo::EstadoDeAnotacion estado, std::uint16_t segundos) {
  protocolo::DirectorioAnotado anotado;
  anotado.estado = estado;
  anotado.segundos_para_renovar = segundos;
  return marco_de(TipoMensaje::directorio_anotado, anotado);
}

protocolo::Marco negado_con(TipoMensaje pedido, protocolo::MotivoDirectorio motivo, std::uint32_t segundos) {
  protocolo::DirectorioNegado negado;
  negado.pedido = pedido;
  negado.motivo = motivo;
  negado.segundos_de_espera = segundos;
  return marco_de(TipoMensaje::directorio_negado, negado);
}

LeidoDelDirectorio leer(FaseDeDirectorio fase, TareaDeDirectorio tarea, const protocolo::Marco& marco,
                        std::uint8_t pings = 0) {
  return leer_del_directorio(fase, tarea, marco, pings);
}
}

TEST_CASE("PruebaDeTrabajoConTopeDeDificultad") {
  for (const std::uint8_t dificultad : std::initializer_list<std::uint8_t>{0, 1, 12, 20}) {
    const auto leido = leer(FaseDeDirectorio::esperando_desafio, TareaDeDirectorio::anotar, desafio_con(dificultad));
    CHECK(leido.que == Que::desafio);
    CHECK(leido.desafio.dificultad == dificultad);
    CHECK(leido.desafio.desafio[0] == 9);
  }
  const auto alta = leer(FaseDeDirectorio::esperando_desafio, TareaDeDirectorio::anotar, desafio_con(21));
  CHECK(alta.que == Que::terminado);
  CHECK(alta.resultado.estado == EstadoDeLista::dificultad_alta);
}

TEST_CASE("DificultadMayorQueVeinteNoSeCalcula") {
  for (const std::uint8_t dificultad : std::initializer_list<std::uint8_t>{21, 22, 23, 24}) {
    for (const auto tarea : {TareaDeDirectorio::anotar, TareaDeDirectorio::baja}) {
      const auto leido = leer(FaseDeDirectorio::esperando_desafio, tarea, desafio_con(dificultad));
      CHECK(leido.que == Que::terminado);
      CHECK(leido.resultado.estado == EstadoDeLista::dificultad_alta);
    }
  }
}

TEST_CASE("AnotadoListadoTermina") {
  const auto leido = leer(FaseDeDirectorio::esperando_respuesta, TareaDeDirectorio::anotar,
                          anotado_con(protocolo::EstadoDeAnotacion::listado, 300));
  CHECK(leido.que == Que::terminado);
  CHECK(leido.resultado.estado == EstadoDeLista::listado);
  CHECK(leido.resultado.segundos == 300);
  const auto baja = leer(FaseDeDirectorio::esperando_respuesta, TareaDeDirectorio::anotar,
                         anotado_con(protocolo::EstadoDeAnotacion::dado_de_baja, 60));
  CHECK(baja.que == Que::cortar);
}

TEST_CASE("AnotadoPendienteTermina") {
  const auto leido = leer(FaseDeDirectorio::esperando_respuesta, TareaDeDirectorio::anotar,
                          anotado_con(protocolo::EstadoDeAnotacion::pendiente, 120));
  CHECK(leido.que == Que::terminado);
  CHECK(leido.resultado.estado == EstadoDeLista::pendiente);
  CHECK(leido.resultado.segundos == 120);
}

TEST_CASE("NegadoDeOtroPedidoCorta") {
  const auto propio = leer(FaseDeDirectorio::esperando_respuesta, TareaDeDirectorio::anotar,
                           negado_con(TipoMensaje::directorio_anotar, protocolo::MotivoDirectorio::lleno, 600));
  CHECK(propio.que == Que::terminado);
  CHECK(propio.resultado.estado == EstadoDeLista::negado);
  REQUIRE(propio.resultado.motivo.has_value());
  CHECK(*propio.resultado.motivo == protocolo::MotivoDirectorio::lleno);
  CHECK(propio.resultado.segundos == 600);
  CHECK(leer(FaseDeDirectorio::esperando_respuesta, TareaDeDirectorio::anotar,
             negado_con(TipoMensaje::directorio_baja, protocolo::MotivoDirectorio::lleno, 600))
            .que == Que::cortar);
  CHECK(leer(FaseDeDirectorio::esperando_respuesta, TareaDeDirectorio::baja,
             negado_con(TipoMensaje::directorio_anotar, protocolo::MotivoDirectorio::lleno, 600))
            .que == Que::cortar);
  CHECK(leer(FaseDeDirectorio::esperando_respuesta, TareaDeDirectorio::anotar,
             negado_con(TipoMensaje::ping, protocolo::MotivoDirectorio::lleno, 600))
            .que == Que::cortar);
}

TEST_CASE("BajaSinFichaQuedaEsperando") {
  const auto no_esta = leer(FaseDeDirectorio::esperando_respuesta, TareaDeDirectorio::baja,
                            negado_con(TipoMensaje::directorio_baja, protocolo::MotivoDirectorio::no_esta, 0));
  CHECK(no_esta.que == Que::terminado);
  CHECK(no_esta.resultado.estado == EstadoDeLista::esperando);
  const auto dada = leer(FaseDeDirectorio::esperando_respuesta, TareaDeDirectorio::baja,
                         anotado_con(protocolo::EstadoDeAnotacion::dado_de_baja, 60));
  CHECK(dada.que == Que::terminado);
  CHECK(dada.resultado.estado == EstadoDeLista::esperando);
  CHECK(leer(FaseDeDirectorio::esperando_respuesta, TareaDeDirectorio::baja,
             anotado_con(protocolo::EstadoDeAnotacion::listado, 60))
            .que == Que::cortar);
  const auto anotar_no_esta = leer(FaseDeDirectorio::esperando_respuesta, TareaDeDirectorio::anotar,
                                   negado_con(TipoMensaje::directorio_anotar, protocolo::MotivoDirectorio::no_esta, 0));
  CHECK(anotar_no_esta.resultado.estado == EstadoDeLista::negado);
}

TEST_CASE("RechazoEsVersionVieja") {
  protocolo::Rechazo rechazo;
  rechazo.motivo = protocolo::MotivoRechazo::servidor_viejo;
  for (const auto fase : {FaseDeDirectorio::esperando_bienvenida, FaseDeDirectorio::esperando_desafio,
                          FaseDeDirectorio::esperando_respuesta}) {
    const auto leido = leer(fase, TareaDeDirectorio::anotar, marco_de(TipoMensaje::rechazo, rechazo));
    CHECK(leido.que == Que::terminado);
    CHECK(leido.resultado.estado == EstadoDeLista::version_vieja);
  }
  protocolo::Marco roto;
  roto.tipo = static_cast<std::uint16_t>(TipoMensaje::rechazo);
  CHECK(leer(FaseDeDirectorio::esperando_bienvenida, TareaDeDirectorio::anotar, roto).que == Que::cortar);
}

TEST_CASE("BienvenidaEnSuFaseAvanza") {
  protocolo::Bienvenida bienvenida;
  bienvenida.protocolo = protocolo::kProtocoloMinimoDelDirectorio;
  const auto marco = marco_de(TipoMensaje::bienvenida, bienvenida);
  CHECK(leer(FaseDeDirectorio::esperando_bienvenida, TareaDeDirectorio::anotar, marco).que == Que::bienvenida);
  CHECK(leer(FaseDeDirectorio::esperando_desafio, TareaDeDirectorio::anotar, marco).que == Que::cortar);
  CHECK(leer(FaseDeDirectorio::esperando_respuesta, TareaDeDirectorio::baja, marco).que == Que::cortar);
}

TEST_CASE("MensajeFueraDeFaseCorta") {
  CHECK(leer(FaseDeDirectorio::esperando_respuesta, TareaDeDirectorio::anotar, desafio_con(0)).que == Que::cortar);
  CHECK(leer(FaseDeDirectorio::esperando_bienvenida, TareaDeDirectorio::anotar, desafio_con(0)).que == Que::cortar);
  CHECK(leer(FaseDeDirectorio::esperando_desafio, TareaDeDirectorio::anotar,
             anotado_con(protocolo::EstadoDeAnotacion::listado, 300))
            .que == Que::cortar);
  CHECK(leer(FaseDeDirectorio::esperando_bienvenida, TareaDeDirectorio::anotar,
             negado_con(TipoMensaje::directorio_anotar, protocolo::MotivoDirectorio::lleno, 60))
            .que == Que::cortar);
  protocolo::DirectorioBaja baja;
  baja.clave[0] = 0x04;
  baja.firma.assign(64, 0x30);
  CHECK(leer(FaseDeDirectorio::esperando_respuesta, TareaDeDirectorio::baja, marco_de(TipoMensaje::directorio_baja, baja)).que ==
        Que::cortar);
  protocolo::Marco sin_cuerpo;
  sin_cuerpo.tipo = static_cast<std::uint16_t>(TipoMensaje::relay_desafio);
  CHECK(leer(FaseDeDirectorio::esperando_desafio, TareaDeDirectorio::anotar, sin_cuerpo).que == Que::cortar);
  protocolo::Marco desconocido;
  desconocido.tipo = 0xFFFF;
  CHECK(leer(FaseDeDirectorio::esperando_desafio, TareaDeDirectorio::anotar, desconocido).que == Que::cortar);
}

TEST_CASE("PingSeContesta") {
  protocolo::Ping ping;
  ping.marca = 0x0102030405060708ULL;
  for (const std::uint8_t pings : std::initializer_list<std::uint8_t>{0, 1}) {
    const auto leido = leer(FaseDeDirectorio::esperando_desafio, TareaDeDirectorio::anotar,
                            marco_de(TipoMensaje::ping, ping), pings);
    CHECK(leido.que == Que::contestar_ping);
    CHECK(leido.marca == 0x0102030405060708ULL);
  }
  protocolo::Pong pong;
  pong.marca = 5;
  CHECK(leer(FaseDeDirectorio::esperando_desafio, TareaDeDirectorio::anotar, marco_de(TipoMensaje::pong, pong)).que ==
        Que::nada);
}

TEST_CASE("MuchosPingsDelDirectorioCortan") {
  protocolo::Ping ping;
  ping.marca = 1;
  for (const std::uint8_t pings : {static_cast<std::uint8_t>(kMaximoPingsDelDirectorio), std::uint8_t{3}, std::uint8_t{255}}) {
    CHECK(leer(FaseDeDirectorio::esperando_desafio, TareaDeDirectorio::anotar, marco_de(TipoMensaje::ping, ping), pings).que ==
          Que::cortar);
  }
  CHECK(leer(FaseDeDirectorio::esperando_respuesta, TareaDeDirectorio::baja, marco_de(TipoMensaje::ping, ping),
             static_cast<std::uint8_t>(kMaximoPingsDelDirectorio - 1))
            .que == Que::contestar_ping);
}
