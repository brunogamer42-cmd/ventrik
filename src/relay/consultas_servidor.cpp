#include "relay/consultas.h"

#include <cstdint>

#include "relay/filtros.h"

namespace ventrik::relay {

namespace {

void admitida(Consulta& consulta, const protocolo::Marco& marco, Contexto& contexto, Instante ahora) {
  const auto pedido = leer_o_cortar<protocolo::RelayAdmitida>(consulta, marco);
  if (!pedido) {
    return;
  }
  const Admision admision = contexto.puentes.admitir(consulta.servidor, pedido->pase, contexto.opciones.personas);
  if (admision == Admision::lleno) {
    negar(consulta, protocolo::TipoMensaje::relay_admitida, protocolo::MotivoRelay::lleno);
    contexto.registro.avisar(EventoRelay::sobre_el_tope, consulta.conexion.origen(), ahora);
  } else if (admision == Admision::no_esta) {
    negar(consulta, protocolo::TipoMensaje::relay_admitida, protocolo::MotivoRelay::no_esta);
  }
  contexto.servidores.contar_admitidas(consulta.servidor, contexto.puentes.admitidas(consulta.servidor), ahora);
}

void cortar_ip(Consulta& consulta, const protocolo::Marco& marco, Contexto& contexto, Instante ahora) {
  const auto pedido = leer_o_cortar<protocolo::RelayCortar>(consulta, marco);
  if (!pedido) {
    return;
  }
  contexto.servidores.bloquear(consulta.servidor, pedido->ip, segundos_de_bloqueo(pedido->segundos), ahora);
  contexto.puentes.cortar_ip(consulta.servidor, pedido->ip);
  contexto.registro.avisar(EventoRelay::cortada_por_el_servidor, pedido->ip, ahora);
}

void alta_de_voz(Consulta& consulta, const protocolo::Marco& marco, Contexto& contexto, Instante ahora) {
  const auto pedido = leer_o_cortar<protocolo::RelayAltaDeVoz>(consulta, marco);
  if (!pedido) {
    return;
  }
  Puente* puente = contexto.puentes.por_pase(consulta.servidor, pedido->pase);
  if (puente == nullptr) {
    negar(consulta, protocolo::TipoMensaje::relay_alta_de_voz, protocolo::MotivoRelay::no_esta);
    return;
  }
  const VozDelRelay::Alta alta = contexto.voz.alta(consulta.servidor, pedido->numero, puente->id, puente->ip, ahora);
  if (alta == VozDelRelay::Alta::ocupado) {
    negar(consulta, protocolo::TipoMensaje::relay_alta_de_voz, protocolo::MotivoRelay::no_permitido);
  } else if (alta == VozDelRelay::Alta::demasiados) {
    negar(consulta, protocolo::TipoMensaje::relay_alta_de_voz, protocolo::MotivoRelay::lleno);
  }
}

void anotar_codigo(Consulta& consulta, const protocolo::Marco& marco, Contexto& contexto) {
  const auto pedido = leer_o_cortar<protocolo::RelayAnotarCodigo>(consulta, marco);
  if (!pedido) {
    return;
  }
  if (!contexto.codigos.anotar(consulta.servidor, *pedido, ahora_ms_de_pared())) {
    negar(consulta, protocolo::TipoMensaje::relay_anotar_codigo, protocolo::MotivoRelay::no_permitido);
  }
}

}

void atender_servidor(Consulta& consulta, const protocolo::Marco& marco, Contexto& contexto, Instante ahora) {
  ServidorAnotado* anotado = contexto.servidores.por_id(consulta.servidor);
  if (anotado == nullptr || !consulta.anotado || anotado->consulta != consulta.id) {
    consulta.conexion.cortar();
    return;
  }
  switch (static_cast<protocolo::TipoMensaje>(marco.tipo)) {
    case protocolo::TipoMensaje::relay_admitida:
      admitida(consulta, marco, contexto, ahora);
      break;
    case protocolo::TipoMensaje::relay_cortar:
      cortar_ip(consulta, marco, contexto, ahora);
      break;
    case protocolo::TipoMensaje::relay_alta_de_voz:
      alta_de_voz(consulta, marco, contexto, ahora);
      break;
    case protocolo::TipoMensaje::relay_baja_de_voz:
      if (const auto pedido = leer_o_cortar<protocolo::RelayBajaDeVoz>(consulta, marco)) {
        contexto.voz.baja(consulta.servidor, pedido->numero);
      }
      break;
    case protocolo::TipoMensaje::relay_anotar_codigo:
      anotar_codigo(consulta, marco, contexto);
      break;
    case protocolo::TipoMensaje::relay_quitar_codigo:
      if (const auto pedido = leer_o_cortar<protocolo::RelayQuitarCodigo>(consulta, marco)) {
        contexto.codigos.quitar(consulta.servidor, pedido->huella_lenta);
      }
      break;
    default:
      consulta.conexion.cortar();
      break;
  }
}

}
