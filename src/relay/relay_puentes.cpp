#include "relay/relay.h"

#include <algorithm>
#include <chrono>

namespace ventrik::relay {

void Relay::armar_puentes(Listos& listos, Instante& plazo, Instante ahora) {
  for (const auto& puente : puentes_.todos()) {
    if (!puente || puente->cortar) {
      continue;
    }
    if (puente->etapa == EtapaPuente::saludando) {
      poner(listos, puente->programa.socket, true, false);
      continue;
    }
    if (puente->etapa == EtapaPuente::esperando_datos) {
      continue;
    }
    if (puente->etapa == EtapaPuente::unido || puente->etapa == EtapaPuente::admitido) {
      ServidorAnotado* destino = servidores_.por_id(puente->servidor);
      if (destino == nullptr) {
        plazo = ahora;
        continue;
      }
      const bool admitido = puente->etapa == EtapaPuente::admitido;
      const bool leer_programa = quiere_leer(puente->programa, puente->punta_servidor, *destino, total_, admitido, ahora);
      const bool leer_servidor = quiere_leer(puente->punta_servidor, puente->programa, *destino, total_, admitido, ahora);
      poner(listos, puente->programa.socket, leer_programa, puente->programa.enviado < puente->programa.salida.size());
      poner(listos, puente->punta_servidor.socket, leer_servidor, puente->punta_servidor.enviado < puente->punta_servidor.salida.size());
      if (!leer_programa || !leer_servidor) {
        CubetaDeBytes& cubeta = admitido ? destino->velocidad : destino->velocidad_otras;
        const auto falta = std::max(total_.hasta_tener(1, ahora), cubeta.hasta_tener(1, ahora));
        if (falta.count() > 0) {
          plazo = std::min(plazo, ahora + falta);
        }
      }
    }
  }
}

void Relay::avanzar_puentes(const Listos& listos, Instante ahora) {
  auto& puentes = puentes_.todos();
  if (puentes.empty()) {
    return;
  }
  Contexto contexto_de_ahora = contexto();
  const std::size_t cantidad = puentes.size();
  const std::size_t inicio = ronda_++ % cantidad;
  for (std::size_t paso = 0; paso < cantidad; ++paso) {
    if (paso > 0 && paso % kPuentesEntreUdp == 0) {
      atender_udp(udp4_, ahora);
      atender_udp(udp6_, ahora);
    }
    Puente& puente = *puentes[(inicio + paso) % cantidad];
    if (puente.cortar) {
      continue;
    }
    if (puente.etapa == EtapaPuente::saludando) {
      if (!para_leer(listos, puente.programa.socket)) {
        continue;
      }
      const auto estado = puente.saludo.juntar(puente.programa.socket);
      if (estado == JuntaDeSaludo::Estado::falta) {
        continue;
      }
      const auto saludo = puente.saludo.saludo();
      const Llamado llamado = estado == JuntaDeSaludo::Estado::malo || !saludo
          ? Llamado::cortar
          : puentes_.revisar_saludo(puente, *saludo, servidores_, ahora);
      if (llamado == Llamado::avisar_al_servidor) {
        avisar_persona(contexto_de_ahora, puente);
      } else if (llamado == Llamado::cortar) {
        puente.cortar = true;
        registro_.avisar(EventoRelay::puente_sin_servidor, puente.ip, ahora);
        proteccion_.fallo(puente.ip, ahora);
      } else if (llamado == Llamado::lleno) {
        puente.cortar = true;
        registro_.avisar(EventoRelay::sobre_el_tope, puente.ip, ahora);
      }
      continue;
    }
    if (puente.etapa == EtapaPuente::esperando_datos) {
      continue;
    }
    if (puente.etapa == EtapaPuente::unido || puente.etapa == EtapaPuente::admitido) {
      ServidorAnotado* destino = servidores_.por_id(puente.servidor);
      if (destino == nullptr) {
        puente.cortar = true;
        continue;
      }
      const Permisos permisos{
        para_leer(listos, puente.programa.socket),
        para_leer(listos, puente.punta_servidor.socket),
        para_escribir(listos, puente.programa.socket),
        para_escribir(listos, puente.punta_servidor.socket)
      };
      if (permisos.leer_programa || permisos.leer_servidor || permisos.escribir_programa || permisos.escribir_servidor) {
        bombear(puente, *destino, servidores_, total_, permisos, ahora);
      }
    }
  }
}

void Relay::avanzar_pruebas(Instante ahora) {
  if (pruebas_.cuantas() == 0) {
    return;
  }
  for (const auto& terminada : pruebas_.avanzar(udp4_, udp6_, ahora)) {
    const auto it = std::find_if(consultas_.begin(), consultas_.end(), [&](const std::unique_ptr<Consulta>& c) {
      return c && c->id == terminada.consulta;
    });
    if (it == consultas_.end() || !*it) {
      continue;
    }
    auto& conexion = (*it)->conexion;
    if (conexion.cortada()) {
      continue;
    }
    conexion.mandar(terminada.resultado);
    registro_.avisar(EventoRelay::prueba_de_puerto, conexion.origen(), ahora);
  }
}

}
