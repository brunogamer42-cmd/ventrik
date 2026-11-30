#include "directory/comprobaciones.h"

#include "common/cifrado/clave.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_mensajes.h"
#include "relay/enchufes.h"
#include "server/proteccion.h"

#include <algorithm>
#include <chrono>

namespace ventrik::directorio {
namespace {
constexpr std::chrono::seconds kVentanaDeCortes{60};
}

std::vector<Comprobada> Comprobaciones::avanzar(const relay::Listos& listos, Instante ahora) {
  std::vector<Comprobada> salida;

  for (auto& cual : en_curso_) {
    if (!cual.socket.valido()) {
      continue;
    }

    if (ahora >= cual.vence) {
      terminar(cual, false, ahora, salida);
      continue;
    }

    bool recien = false;
    if (!cual.conectado) {
      switch (red::revisar_conexion(cual.socket)) {
        case red::Conectando::esperar:
          continue;
        case red::Conectando::fallo:
          terminar(cual, false, ahora, salida);
          continue;
        case red::Conectando::listo:
          cual.conectado = true;
          recien = true;
          break;
      }
    }

    if (cual.enviado < cual.salida.size() && (recien || relay::para_escribir(listos, cual.socket))) {
      const auto ido = relay::enviar_tcp(cual.socket,
                                         gsl::span<const std::uint8_t>(cual.salida).subspan(cual.enviado));
      if (!ido) {
        terminar(cual, false, ahora, salida);
        continue;
      }
      cual.enviado += *ido;
    }

    if (cual.enviado == cual.salida.size() && relay::para_leer(listos, cual.socket)) {
      const auto leido = relay::recibir_tcp(cual.socket,
                                            gsl::span<std::uint8_t>(cual.entrada).subspan(cual.recibido));
      if (leido.estado == relay::Lectura::esperar) {
        continue;
      }
      if (leido.estado == relay::Lectura::cerrado) {
        terminar(cual, false, ahora, salida);
        continue;
      }
      cual.recibido += leido.largo;
    }

    const auto firma = protocolo::leer_respuesta_de_comprobacion(
        gsl::span<const std::uint8_t>(cual.entrada.data(), cual.recibido));
    if (firma) {
      const auto bien = cifrado::verificar_firma(
          cual.pedido.clave,
          protocolo::lo_que_se_firma(protocolo::kEtiquetaComprobacion, huella_, cual.desafio),
          *firma);
      terminar(cual, bien, ahora, salida);
      continue;
    }

    if (cual.recibido == cual.entrada.size()) {
      terminar(cual, false, ahora, salida);
    }
  }

  en_curso_.erase(std::remove_if(en_curso_.begin(), en_curso_.end(),
                                 [](const EnCurso& cual) { return !cual.socket.valido(); }),
                  en_curso_.end());

  for (auto it = destinos_.begin(); it != destinos_.end();) {
    auto& destino = it->second;
    for (auto& cortes : destino.cortes) {
      cortes.erase(std::remove_if(cortes.begin(), cortes.end(),
                                  [ahora](Instante corte) { return corte + kVentanaDeCortes <= ahora; }),
                   cortes.end());
    }

    const bool sin_abiertas = destino.abiertas[0] == 0 && destino.abiertas[1] == 0;
    const bool sin_cortes = destino.cortes[0].empty() && destino.cortes[1].empty();
    const bool sin_proxima = !(ahora < destino.proxima_conexion);
    bool alguna_en_curso = false;
    for (const auto& cual : en_curso_) {
      if (servidor::clave_de_tope(cual.destino) == it->first) {
        alguna_en_curso = true;
        break;
      }
    }

    if (sin_abiertas && sin_cortes && sin_proxima && !alguna_en_curso) {
      it = destinos_.erase(it);
    } else {
      ++it;
    }
  }

  return salida;
}

void Comprobaciones::terminar(EnCurso& cual, bool bien, Instante ahora, std::vector<Comprobada>& salida) {
  salida.push_back(Comprobada{cual.pedido.huella, bien, cual.pedido.vuelta});

  auto& destino = destinos_[servidor::clave_de_tope(cual.destino)];

  if (cual.pedido.por_relay) {
    const auto clase_actual = clase(cual.pedido);
    if (destino.abiertas[clase_actual] > 0) {
      --destino.abiertas[clase_actual];
    }
    if (!bien) {
      destino.cortes[clase_actual].push_back(ahora);
    }
  }

  cual.socket = red::Socket();
}

}
