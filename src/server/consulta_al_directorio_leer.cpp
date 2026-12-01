#include "server/anotaciones.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/mensajes.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/relay.h"

namespace ventrik::servidor {
namespace {

LeidoDelDirectorio terminado_con(protocolo::EstadoDeLista estado, std::optional<protocolo::MotivoDirectorio> motivo,
                                 std::uint32_t segundos) {
  LeidoDelDirectorio salida;
  salida.que = LeidoDelDirectorio::Que::terminado;
  salida.resultado.estado = estado;
  salida.resultado.motivo = motivo;
  salida.resultado.segundos = segundos;
  return salida;
}

}

LeidoDelDirectorio leer_del_directorio(FaseDeDirectorio fase, TareaDeDirectorio tarea, const protocolo::Marco& marco,
                                       std::uint8_t pings) {
  using Que = LeidoDelDirectorio::Que;
  LeidoDelDirectorio salida;
  const auto cuerpo = gsl::span<const std::uint8_t>(marco.cuerpo);
  const auto tipo = static_cast<protocolo::TipoMensaje>(marco.tipo);

  switch (tipo) {
    case protocolo::TipoMensaje::ping: {
      if (pings >= static_cast<std::uint8_t>(kMaximoPingsDelDirectorio)) return {};
      const auto mensaje = protocolo::leer_mensaje<protocolo::Ping>(cuerpo);
      if (!mensaje) return {};
      salida.que = Que::contestar_ping;
      salida.marca = mensaje->marca;
      return salida;
    }
    case protocolo::TipoMensaje::pong: {
      const auto mensaje = protocolo::leer_mensaje<protocolo::Pong>(cuerpo);
      if (!mensaje) return {};
      salida.que = Que::nada;
      return salida;
    }
    case protocolo::TipoMensaje::bienvenida:
      if (fase != FaseDeDirectorio::esperando_bienvenida || !protocolo::leer_bienvenida(cuerpo)) return {};
      salida.que = Que::bienvenida;
      return salida;
    case protocolo::TipoMensaje::rechazo:
      if (!protocolo::leer_rechazo(cuerpo)) return {};
      return terminado_con(protocolo::EstadoDeLista::version_vieja, std::nullopt, 0);
    case protocolo::TipoMensaje::relay_desafio: {
      if (!protocolo::permitido_en_directorio(tipo, protocolo::LadoDeDirectorio::directorio) ||
          fase != FaseDeDirectorio::esperando_desafio) return {};
      const auto mensaje = protocolo::leer_mensaje<protocolo::RelayDesafio>(cuerpo);
      if (!mensaje) return {};
      if (mensaje->dificultad > protocolo::kMaximaDificultadAceptada)
        return terminado_con(protocolo::EstadoDeLista::dificultad_alta, std::nullopt, 0);
      salida.que = Que::desafio;
      salida.desafio = *mensaje;
      return salida;
    }
    case protocolo::TipoMensaje::directorio_anotado: {
      if (!protocolo::permitido_en_directorio(tipo, protocolo::LadoDeDirectorio::directorio) ||
          fase != FaseDeDirectorio::esperando_respuesta) return {};
      const auto mensaje = protocolo::leer_mensaje<protocolo::DirectorioAnotado>(cuerpo);
      if (!mensaje) return {};
      if (tarea == TareaDeDirectorio::anotar) {
        if (mensaje->estado == protocolo::EstadoDeAnotacion::listado)
          return terminado_con(protocolo::EstadoDeLista::listado, std::nullopt, mensaje->segundos_para_renovar);
        if (mensaje->estado == protocolo::EstadoDeAnotacion::pendiente)
          return terminado_con(protocolo::EstadoDeLista::pendiente, std::nullopt, mensaje->segundos_para_renovar);
      } else if (tarea == TareaDeDirectorio::baja &&
                 mensaje->estado == protocolo::EstadoDeAnotacion::dado_de_baja) {
        return terminado_con(protocolo::EstadoDeLista::esperando, std::nullopt, 0);
      }
      return {};
    }
    case protocolo::TipoMensaje::directorio_negado: {
      if (!protocolo::permitido_en_directorio(tipo, protocolo::LadoDeDirectorio::directorio) ||
          fase != FaseDeDirectorio::esperando_respuesta) return {};
      const auto mensaje = protocolo::leer_mensaje<protocolo::DirectorioNegado>(cuerpo);
      if (!mensaje) return {};
      const auto pedido = tarea == TareaDeDirectorio::anotar ? protocolo::TipoMensaje::directorio_anotar
                                                             : protocolo::TipoMensaje::directorio_baja;
      if (mensaje->pedido != pedido) return {};
      if (tarea == TareaDeDirectorio::baja && mensaje->motivo == protocolo::MotivoDirectorio::no_esta)
        return terminado_con(protocolo::EstadoDeLista::esperando, std::nullopt, 0);
      return terminado_con(protocolo::EstadoDeLista::negado, mensaje->motivo, mensaje->segundos_de_espera);
    }
    default:
      return {};
  }
}
}
