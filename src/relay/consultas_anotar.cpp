#include "relay/consultas.h"
#include "common/cifrado/clave.h"

#include <algorithm>
#include <cstdint>

namespace ventrik::relay {

namespace {

void soltar(Consulta* vieja) {
  if (vieja == nullptr) {
    return;
  }
  vieja->anotado = false;
  vieja->servidor = 0;
  vieja->conexion.cortar();
}

}

void anotar(Consulta& consulta, const protocolo::Marco& marco, Contexto& contexto, Instante ahora) {
  const auto pedido = leer_o_cortar<protocolo::RelayAnotar>(consulta, marco);
  if (!pedido) {
    return;
  }
  if (!consulta.desafio) {
    consulta.conexion.cortar();
    return;
  }
  const auto vigente = nuevo_desafio(contexto.servidores.cantidad(), contexto.opciones, ahora);
  if (!vigente) {
    consulta.conexion.cortar();
    return;
  }
  const std::uint8_t pedida = consulta.desafio->dificultad;
  consulta.desafio->dificultad = std::max(pedida, vigente->dificultad);
  const red::Direccion ip = red::normalizada(consulta.conexion.origen());
  cifrado::Huella::Bytes huella{};
  const auto motivo = revisar_anotar(*pedido, *consulta.desafio, contexto.huella_relay.bytes(), ahora, huella);
  if (motivo == protocolo::MotivoRelay::prueba_de_trabajo && pedida < consulta.desafio->dificultad) {
    const auto publica = cifrado::huella_de_publica(pedido->clave);
    if (publica && protocolo::prueba_de_trabajo_valida(consulta.desafio->bytes, publica->bytes(), pedido->prueba_de_trabajo, pedida)) {
      negar(consulta, protocolo::TipoMensaje::relay_anotar, protocolo::MotivoRelay::prueba_de_trabajo);
      al_cifrar(consulta, contexto, ahora);
      return;
    }
  }
  consulta.desafio.reset();
  if (motivo) {
    negar(consulta, protocolo::TipoMensaje::relay_anotar, *motivo);
    contexto.proteccion.fallo(ip, ahora);
    contexto.registro.avisar(*motivo == protocolo::MotivoRelay::prueba_de_trabajo
                                 ? EventoRelay::prueba_de_trabajo_mala
                                 : EventoRelay::firma_invalida,
                             ip, ahora);
    consulta.conexion.despedir();
    return;
  }
  const ResultadoAnotar resultado = contexto.servidores.anotar(huella, ip, consulta.id, ahora);
  if (resultado.servidor == nullptr ||
      (resultado.anotacion != Anotacion::anotado && resultado.anotacion != Anotacion::reemplazo)) {
    protocolo::MotivoRelay motivo_elegido = protocolo::MotivoRelay::lleno;
    EventoRelay evento_elegido = EventoRelay::lleno;
    switch (resultado.anotacion) {
      case Anotacion::demasiado_rapido:
        motivo_elegido = protocolo::MotivoRelay::demasiado_rapido;
        evento_elegido = EventoRelay::demasiado_rapido;
        break;
      case Anotacion::cuota:
        motivo_elegido = protocolo::MotivoRelay::cuota;
        evento_elegido = EventoRelay::cuota_agotada;
        break;
      case Anotacion::bloqueada:
        motivo_elegido = protocolo::MotivoRelay::bloqueada;
        evento_elegido = EventoRelay::bloqueada;
        break;
      default:
        break;
    }
    negar(consulta, protocolo::TipoMensaje::relay_anotar, motivo_elegido);
    contexto.registro.avisar(evento_elegido, ip, ahora);
    consulta.conexion.despedir();
    return;
  }
  if (resultado.consulta_vieja) {
    Consulta* vieja = consulta_por_id(contexto, *resultado.consulta_vieja);
    if (vieja != &consulta) {
      soltar(vieja);
    }
  }
  if (resultado.consulta_cedida) {
    Consulta* cedida = consulta_por_id(contexto, *resultado.consulta_cedida);
    if (cedida != nullptr) {
      const std::uint32_t id_cedido = cedida->servidor;
      contexto.puentes.cortar_servidor(id_cedido);
      contexto.voz.servidor_fuera(id_cedido);
      contexto.codigos.quitar_de(id_cedido);
      contexto.registro.avisar(EventoRelay::cedido, cedida->conexion.origen(), ahora);
      soltar(cedida);
    }
  }
  ServidorAnotado& nuevo = *resultado.servidor;
  consulta.servidor = nuevo.id;
  consulta.lado = protocolo::LadoDeConsulta::servidor;
  protocolo::RelayAnotado anotado;
  anotado.tope_personas = contexto.opciones.personas;
  anotado.tope_bytes_por_segundo = contexto.opciones.bytes_por_segundo_servidor;
  anotado.cuota_diaria = contexto.opciones.cuota_diaria_servidor;
  anotado.ip_publica = ip;
  consulta.conexion.mandar(anotado);
  consulta.anotado = true;
  protocolo::RelayTestigo testigo;
  testigo.testigo = nuevo.testigo;
  consulta.conexion.mandar(testigo);
  contexto.voz.servidor_nuevo(nuevo.id, nuevo.testigo, ip);
  contexto.proteccion.saludo_completo(ip, ahora);
  contexto.registro.avisar(EventoRelay::anotado, ip, ahora);
}

}
