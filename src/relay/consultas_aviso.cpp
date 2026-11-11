#include "relay/consultas.h"

namespace ventrik::relay {

void al_cifrar(Consulta& consulta, Contexto& contexto, Instante ahora) {
  consulta.desafio = nuevo_desafio(contexto.servidores.cantidad(), contexto.opciones, ahora);
  if (!consulta.desafio) {
    consulta.conexion.cortar();
    return;
  }
  protocolo::RelayDesafio desafio;
  desafio.desafio = consulta.desafio->bytes;
  desafio.dificultad = consulta.desafio->dificultad;
  consulta.conexion.mandar(desafio);
}

void avisar_persona(Contexto& contexto, const Puente& puente) {
  ServidorAnotado* destino = contexto.servidores.por_id(puente.servidor);
  if (destino == nullptr) {
    return;
  }
  Consulta* consulta = consulta_por_id(contexto, destino->consulta);
  if (consulta == nullptr || !consulta->anotado || consulta->servidor != destino->id) {
    return;
  }
  protocolo::RelayPersonaNueva aviso;
  aviso.pase = puente.pase;
  aviso.ip = puente.ip;
  consulta->conexion.mandar(aviso);
}

}
