#include "relay/relay.h"
#include "relay/filtros.h"

#include <algorithm>
#include <vector>

namespace ventrik::relay {

void Relay::avanzar_consultas(const Listos& listos, Instante ahora) {
  Contexto contexto_de_ahora = contexto();
  std::vector<protocolo::Marco> marcos;
  for (std::size_t i = 0; i < consultas_.size(); ++i) {
    Consulta& consulta = *consultas_[i];
    if (consulta.conexion.cortada()) {
      continue;
    }
    if (!para_leer(listos, consulta.conexion.socket()) && !para_escribir(listos, consulta.conexion.socket()) &&
        !consulta.conexion.datos_guardados()) {
      continue;
    }
    marcos.clear();
    const auto avance = consulta.conexion.avanzar(ahora, marcos);
    if (avance == ConexionDeConsulta::Avance::cortar && !consulta.conexion.cifrada()) {
      proteccion_.fallo(consulta.conexion.origen(), ahora);
    }
    if (avance == ConexionDeConsulta::Avance::cifrada_recien) {
      al_cifrar(consulta, contexto_de_ahora, ahora);
    }
    for (const auto& marco : marcos) {
      if (consulta.conexion.cortada()) {
        break;
      }
      atender(consulta, marco, contexto_de_ahora, ahora);
    }
  }
}

void Relay::vencer(Instante ahora) {
  for (auto& entrante : entrantes_) {
    if (entrante->socket.valido() && ahora >= entrante->limite) {
      proteccion_.fallo(entrante->origen, ahora);
      entrante->socket = red::Socket();
    }
  }
  for (auto& consulta : consultas_) {
    ConexionDeConsulta& c = consulta->conexion;
    if (c.cortada()) {
      continue;
    }
    if (!c.cifrada()) {
      if (ahora >= c.limite()) {
        proteccion_.fallo(c.origen(), ahora);
        c.cortar();
      }
    } else {
      const auto inactividad = consulta->anotado ? opciones_.inactividad_servidor : opciones_.inactividad_programa;
      const bool vieja = !consulta->anotado &&
                         ahora >= c.limite() - opciones_.tiempo_para_saludar + 2 * opciones_.inactividad_programa;
      if (vieja || ahora - c.ultimo_dato() >= inactividad) {
        c.cortar();
      }
    }
  }
  for (const auto& puente : puentes_.todos()) {
    if (puente->etapa == EtapaPuente::saludando && !puente->cortar && ahora >= puente->limite) {
      proteccion_.fallo(puente->ip, ahora);
    }
  }
  puentes_.vencer(ahora);
  voz_.vencer(ahora);
  codigos_.vencer(ahora_ms_de_pared());
}

void Relay::quitar_terminadas(Instante ahora) {
  for (auto& consulta : consultas_) {
    if (!consulta->conexion.cortada()) {
      continue;
    }
    pruebas_.olvidar(consulta->id);
    if (consulta->lado == protocolo::LadoDeConsulta::servidor && consulta->anotado) {
      ServidorAnotado* destino = servidores_.por_consulta(consulta->id);
      if (destino != nullptr) {
        const std::uint32_t id = destino->id;
        registro_.avisar(EventoRelay::se_fue, destino->ip, ahora);
        puentes_.cortar_servidor(id);
        voz_.servidor_fuera(id);
        codigos_.quitar_de(id);
        servidores_.quitar(id);
      }
    }
  }
  consultas_.erase(std::remove_if(consultas_.begin(), consultas_.end(),
                                   [](const std::unique_ptr<Consulta>& c) { return c->conexion.cortada(); }),
                   consultas_.end());
  entrantes_.erase(std::remove_if(entrantes_.begin(), entrantes_.end(),
                                   [](const std::unique_ptr<Entrante>& e) { return !e->socket.valido(); }),
                   entrantes_.end());
  const std::vector<std::uint32_t> quitados = puentes_.quitar_cortados();
  for (const auto id : quitados) {
    voz_.baja_del_puente(id);
  }
  if (!quitados.empty()) {
    for (auto& anotado : servidores_.todos()) {
      servidores_.contar_admitidas(anotado->id, puentes_.admitidas(anotado->id), ahora);
    }
  }
  anotados_ = servidores_.cantidad();
}

}
