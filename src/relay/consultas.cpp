#include "relay/consultas.h"

#include <variant>

#include "common/protocol/mensajes.h"
#include "common/protocol/negociacion.h"

namespace ventrik::relay {

void atender(Consulta& consulta, const protocolo::Marco& marco, Contexto& contexto, Instante ahora) {
  const auto tipo = static_cast<protocolo::TipoMensaje>(marco.tipo);
  if (!protocolo::permitido_en_consultas(tipo, consulta.lado, consulta.anotado)) {
    consulta.conexion.cortar();
    return;
  }
  switch (tipo) {
    case protocolo::TipoMensaje::ping: {
      if (const auto ping = leer_o_cortar<protocolo::Ping>(consulta, marco)) {
        protocolo::Pong pong;
        pong.marca = ping->marca;
        consulta.conexion.mandar(pong);
      }
      break;
    }
    case protocolo::TipoMensaje::pong:
      leer_o_cortar<protocolo::Pong>(consulta, marco);
      break;
    case protocolo::TipoMensaje::relay_pedir_ip: {
      if (leer_o_cortar<protocolo::RelayPedirIp>(consulta, marco)) {
        protocolo::RelayIp ip;
        ip.ip = red::normalizada(consulta.conexion.origen());
        consulta.conexion.mandar(ip);
      }
      break;
    }
    case protocolo::TipoMensaje::hola:
      saludar(consulta.conexion, marco.cuerpo, protocolo::ConfigServidor{});
      break;
    case protocolo::TipoMensaje::relay_anotar:
      anotar(consulta, marco, contexto, ahora);
      break;
    default:
      if (consulta.lado == protocolo::LadoDeConsulta::servidor) {
        atender_servidor(consulta, marco, contexto, ahora);
      } else {
        atender_programa(consulta, marco, contexto, ahora);
      }
      break;
  }
}

}
