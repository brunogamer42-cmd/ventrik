#include "client/envio_de_reportes.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/pedidos.h"
#include <utility>

namespace ventrik::cliente {

namespace {

PasoDelBuzon cerrar(VueltaDelBuzon& vuelta, ResultadoDelBuzon resultado, std::uint32_t numero = 0, std::uint32_t segundos = 0) {
  FinDelBuzon fin;
  fin.resultado = resultado;
  fin.numero = numero;
  fin.segundos = segundos;
  vuelta.fin = fin;
  return PasoDelBuzon::terminar;
}

}

PasoDelBuzon atender_marco_del_buzon(VueltaDelBuzon& vuelta, const protocolo::Marco& marco) {
  using protocolo::TipoMensaje;

  const auto tipo = static_cast<TipoMensaje>(marco.tipo);
  gsl::span<const std::uint8_t> cuerpo(marco.cuerpo);

  switch (tipo) {
    case TipoMensaje::relay_desafio: {
      if (vuelta.desafio.has_value()) {
        return cerrar(vuelta, ResultadoDelBuzon::cortado);
      }
      auto desafio = protocolo::leer_mensaje<protocolo::RelayDesafio>(cuerpo);
      if (!desafio) {
        return cerrar(vuelta, ResultadoDelBuzon::cortado);
      }
      if (desafio->dificultad > protocolo::kMaximaDificultadAceptada) {
        return cerrar(vuelta, ResultadoDelBuzon::dificil);
      }
      vuelta.desafio = *desafio;
      return PasoDelBuzon::pedir;
    }
    case TipoMensaje::directorio_reporte_recibido: {
      if (!vuelta.desafio.has_value() || vuelta.consulta) {
        return cerrar(vuelta, ResultadoDelBuzon::cortado);
      }
      auto recibido = protocolo::leer_mensaje<protocolo::DirectorioReporteRecibido>(cuerpo);
      if (!recibido) {
        return cerrar(vuelta, ResultadoDelBuzon::cortado);
      }
      return cerrar(vuelta, ResultadoDelBuzon::listo, recibido->numero);
    }
    case TipoMensaje::directorio_estado_de_reportes: {
      if (!vuelta.desafio.has_value() || !vuelta.consulta) {
        return cerrar(vuelta, ResultadoDelBuzon::cortado);
      }
      auto estados = protocolo::leer_mensaje<protocolo::DirectorioEstadoDeReportes>(cuerpo);
      if (!estados) {
        return cerrar(vuelta, ResultadoDelBuzon::cortado);
      }
      auto paso = cerrar(vuelta, ResultadoDelBuzon::listo);
      vuelta.fin->estados = std::move(estados->reportes);
      return paso;
    }
    case TipoMensaje::directorio_negado: {
      auto negado = protocolo::leer_mensaje<protocolo::DirectorioNegado>(cuerpo);
      if (!negado) {
        return cerrar(vuelta, ResultadoDelBuzon::cortado);
      }
      switch (negado->motivo) {
        case protocolo::MotivoDirectorio::demasiado_rapido:
        case protocolo::MotivoDirectorio::demasiados_desde_tu_red:
          return cerrar(vuelta, ResultadoDelBuzon::demasiado_rapido, 0, negado->segundos_de_espera);
        case protocolo::MotivoDirectorio::buzon_lleno:
          return cerrar(vuelta, ResultadoDelBuzon::lleno, 0, negado->segundos_de_espera);
        case protocolo::MotivoDirectorio::no_permitido:
          return cerrar(vuelta, ResultadoDelBuzon::sin_buzon);
        case protocolo::MotivoDirectorio::no_esta:
          if (vuelta.consulta) {
            return cerrar(vuelta, ResultadoDelBuzon::listo);
          }
          return cerrar(vuelta, ResultadoDelBuzon::rechazado);
        default:
          return cerrar(vuelta, ResultadoDelBuzon::rechazado);
      }
    }
    case TipoMensaje::bienvenida: {
      if (protocolo::leer_bienvenida(cuerpo)) {
        return PasoDelBuzon::seguir;
      }
      return cerrar(vuelta, ResultadoDelBuzon::cortado);
    }
    case TipoMensaje::rechazo: {
      if (protocolo::leer_rechazo(cuerpo)) {
        return cerrar(vuelta, ResultadoDelBuzon::sin_buzon);
      }
      return cerrar(vuelta, ResultadoDelBuzon::cortado);
    }
    case TipoMensaje::ping:
    case TipoMensaje::pong:
      return PasoDelBuzon::seguir;
    default:
      return cerrar(vuelta, ResultadoDelBuzon::cortado);
  }
}

}
