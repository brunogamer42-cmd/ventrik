#include "client/codigo_por_relay.h"
#include "client/direcciones_aceptables.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "common/cifrado/secreto.h"
#include "common/cifrado/tls.h"
#include "common/protocol/huella_lenta.h"
#include "common/protocol/relay.h"
#include "relay/consulta.h"

namespace ventrik::cliente {

namespace {

CodigoEncontrado terminar(std::optional<protocolo::CodigoLento>& lento,
                          std::optional<protocolo::RelayBuscarCodigo>& pedido, CodigoEncontrado resultado) {
  if (lento) {
    cifrado::borrar(gsl::span<std::uint8_t>(lento->busqueda.data(), lento->busqueda.size()));
    lento.reset();
  }
  if (pedido) {
    cifrado::borrar(gsl::span<std::uint8_t>(pedido->huella_lenta.data(), pedido->huella_lenta.size()));
  }
  return resultado;
}

}

CodigoEncontrado buscar_codigo(const protocolo::RelayConocido& relay, const protocolo::CodigoCorto& codigo,
                               std::chrono::milliseconds plazo, const red::Socket* cancelar) {
  auto lento = protocolo::huella_lenta(codigo);
  if (!lento) {
    return {Busqueda::sin_relay, {}};
  }

  std::optional<protocolo::RelayBuscarCodigo> pedido;

  std::vector<red::Direccion> destinos;
  if (relay.camino.tipo == protocolo::TipoDeCamino::nombre) {
    destinos = solo_aceptables(red::resolver(relay.camino.nombre, relay.camino.direccion.puerto));
  } else {
    destinos.push_back(relay.camino.direccion);
  }
  if (destinos.empty()) {
    return terminar(lento, pedido, {Busqueda::sin_relay, {}});
  }

  const auto limite = std::chrono::steady_clock::now() + plazo;

  auto conectado = red::conectar_a_alguna(destinos, plazo, cancelar);
  if (!conectado) {
    return terminar(lento, pedido, {Busqueda::sin_relay, {}});
  }

  auto config = cifrado::ConfigTls::para_programa();
  if (!config) {
    return terminar(lento, pedido, {Busqueda::sin_relay, {}});
  }

  relay::ConexionDeConsulta consulta(std::move(conectado->socket), conectado->destino, *config, limite);
  if (!consulta.exigir_huella(cifrado::Huella(relay.huella))) {
    return terminar(lento, pedido, {Busqueda::sin_relay, {}});
  }

  while (true) {
    const auto antes = consulta.ultimo_dato();
    std::vector<protocolo::Marco> marcos;
    const auto avance = consulta.avanzar(std::chrono::steady_clock::now(), marcos);
    bool recien_cifrada = false;

    if (avance == relay::ConexionDeConsulta::Avance::cifrada_recien) {
      if (!consulta.huella_confirmada()) {
        return terminar(lento, pedido, {Busqueda::sin_relay, {}});
      }
      pedido = protocolo::RelayBuscarCodigo{lento->busqueda};
      consulta.mandar(*pedido);
      recien_cifrada = true;
    }

    for (const auto& marco : marcos) {
      const auto tipo = static_cast<protocolo::TipoMensaje>(marco.tipo);
      if (tipo == protocolo::TipoMensaje::relay_codigo) {
        auto mensaje = protocolo::leer_mensaje<protocolo::RelayCodigo>(gsl::span<const std::uint8_t>(marco.cuerpo));
        if (mensaje && pedido && consulta.huella_confirmada()) {
          if (protocolo::prueba_lenta_valida(*lento, mensaje->huella_servidor, mensaje->prueba)) {
            CodigoEncontrado resultado;
            resultado.busqueda = Busqueda::encontrado;
            resultado.huella_servidor = mensaje->huella_servidor;
            return terminar(lento, pedido, resultado);
          }
          return terminar(lento, pedido, {Busqueda::no_esta, {}});
        }
        return terminar(lento, pedido, {Busqueda::sin_relay, {}});
      }
      if (tipo == protocolo::TipoMensaje::relay_negado) {
        auto mensaje = protocolo::leer_mensaje<protocolo::RelayNegado>(gsl::span<const std::uint8_t>(marco.cuerpo));
        if (mensaje && mensaje->pedido == protocolo::TipoMensaje::relay_buscar_codigo &&
            mensaje->motivo == protocolo::MotivoRelay::no_esta) {
          return terminar(lento, pedido, {Busqueda::no_esta, {}});
        }
        return terminar(lento, pedido, {Busqueda::sin_relay, {}});
      }
      if (tipo != protocolo::TipoMensaje::ping && tipo != protocolo::TipoMensaje::pong &&
          tipo != protocolo::TipoMensaje::relay_desafio) {
        return terminar(lento, pedido, {Busqueda::sin_relay, {}});
      }
    }

    if (avance == relay::ConexionDeConsulta::Avance::cortar) {
      return terminar(lento, pedido, {Busqueda::sin_relay, {}});
    }

    const auto ahora = std::chrono::steady_clock::now();
    if (ahora >= limite) {
      return terminar(lento, pedido, {Busqueda::sin_relay, {}});
    }

    if (recien_cifrada || (consulta.datos_guardados() && consulta.ultimo_dato() != antes)) {
      continue;
    }

    auto falta = std::chrono::duration_cast<std::chrono::milliseconds>(limite - ahora);
    if (falta.count() < 0) {
      falta = std::chrono::milliseconds(0);
    }
    const auto espera = red::esperar(consulta.socket(), true, consulta.quiere_escribir(), falta, cancelar);
    if (espera == red::Espera::error) {
      return terminar(lento, pedido, {Busqueda::sin_relay, {}});
    }
  }
}

}
