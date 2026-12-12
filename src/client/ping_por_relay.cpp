#include <chrono>
#include <cstdint>
#include <optional>
#include <vector>

#include "client/ping_de_explorar.h"
#include "client/lista_del_directorio.h"
#include "common/cifrado/tls.h"
#include "common/cifrado/inicio.h"
#include "common/protocol/mensajes.h"
#include "common/protocol/negociacion.h"
#include "common/protocol/pedidos.h"
#include "relay/consulta.h"

namespace ventrik::cliente {

std::optional<std::uint16_t> medir_relay(const protocolo::RelayDeFicha& relay, const red::Socket* cancelar) {
  if (relay.camino.tipo == protocolo::TipoDeCamino::nombre) {
    return std::nullopt;
  }

  const auto limite = std::chrono::steady_clock::now() + kPlazoPingRelay;
  const std::vector<red::Direccion> destinos{relay.camino.direccion};
  auto conectado = red::conectar_a_alguna(gsl::span<const red::Direccion>(destinos), kPlazoPingRelay, cancelar);
  if (!conectado || std::chrono::steady_clock::now() >= limite) {
    return std::nullopt;
  }

  auto config = cifrado::ConfigTls::para_programa();
  if (!config) {
    return std::nullopt;
  }

  relay::ConexionDeConsulta consulta(std::move(conectado->socket), conectado->destino, *config, limite);
  if (!consulta.exigir_huella(cifrado::Huella(relay.huella))) {
    return std::nullopt;
  }

  const auto hola = hola_del_programa();
  protocolo::Ping ping;
  if (cifrado::aleatorio(nullptr, reinterpret_cast<unsigned char*>(&ping.marca), sizeof(ping.marca)) != 0) {
    return std::nullopt;
  }

  bool ping_mandado = false;
  auto instante_ping = std::chrono::steady_clock::now();

  while (true) {
    const auto antes = consulta.ultimo_dato();
    std::vector<protocolo::Marco> marcos;
    const auto avance = consulta.avanzar(std::chrono::steady_clock::now(), marcos);
    bool mando = false;

    if (avance == relay::ConexionDeConsulta::Avance::cifrada_recien) {
      if (!consulta.huella_confirmada()) {
        return std::nullopt;
      }
      consulta.mandar(hola);
      mando = true;
    }

    for (const auto& marco : marcos) {
      const auto tipo = static_cast<protocolo::TipoMensaje>(marco.tipo);
      if (tipo == protocolo::TipoMensaje::rechazo) {
        return std::nullopt;
      } else if (tipo == protocolo::TipoMensaje::bienvenida) {
        if (ping_mandado) {
          return std::nullopt;
        }
        const auto bienvenida = protocolo::leer_bienvenida(gsl::span<const std::uint8_t>(marco.cuerpo));
        if (!bienvenida || !protocolo::aceptar_bienvenida(hola.hola, *bienvenida)) {
          return std::nullopt;
        }
        consulta.mandar(ping);
        instante_ping = std::chrono::steady_clock::now();
        ping_mandado = true;
        mando = true;
      } else if (tipo == protocolo::TipoMensaje::pong) {
        if (!ping_mandado) {
          return std::nullopt;
        }
        const auto pong = protocolo::leer_mensaje<protocolo::Pong>(gsl::span<const std::uint8_t>(marco.cuerpo));
        if (!pong || pong->marca != ping.marca) {
          continue;
        }
        const auto ahora_pong = std::chrono::steady_clock::now();
        if (ahora_pong >= limite) {
          return std::nullopt;
        }
        const auto duracion = std::chrono::duration_cast<std::chrono::milliseconds>(ahora_pong - instante_ping);
        return static_cast<std::uint16_t>(duracion.count());
      } else if (tipo == protocolo::TipoMensaje::ping || tipo == protocolo::TipoMensaje::relay_desafio) {
        continue;
      } else {
        return std::nullopt;
      }
    }

    if (avance == relay::ConexionDeConsulta::Avance::cortar) {
      return std::nullopt;
    }

    const auto ahora = std::chrono::steady_clock::now();
    if (ahora >= limite) {
      return std::nullopt;
    }

    if (mando || (consulta.datos_guardados() && consulta.ultimo_dato() != antes)) {
      continue;
    }

    auto falta = std::chrono::duration_cast<std::chrono::milliseconds>(limite - ahora);
    if (falta.count() < 0) {
      falta = std::chrono::milliseconds(0);
    }
    const auto espera = red::esperar(consulta.socket(), true, consulta.quiere_escribir(), falta, cancelar);
    if (espera == red::Espera::error) {
      return std::nullopt;
    }
  }
}

}
