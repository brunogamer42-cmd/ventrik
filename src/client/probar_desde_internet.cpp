#include "client/probar_desde_internet.h"
#include "client/direcciones_aceptables.h"

#include <chrono>
#include <optional>
#include <utility>
#include <vector>

#include "common/cifrado/tls.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/hola_envuelto.h"
#include "common/protocol/relay.h"
#include "common/version.h"
#include "relay/consulta.h"

namespace ventrik::cliente {

PruebaDesdeInternet probar_desde_internet(const protocolo::RelayConocido& relay, std::uint16_t puerto,
                                          const AbrirPuerto& abrir, std::chrono::milliseconds plazo,
                                          const red::Socket* cancelar, bool por_directorio) {
  PruebaDesdeInternet resultado;
  auto con = [&](Alcance alcance) {
    resultado.alcance = alcance;
    return resultado;
  };
  auto cortado = [&]() {
    return cancelar != nullptr &&
           red::esperar(*cancelar, true, false, std::chrono::milliseconds(0)) == red::Espera::lista;
  };
  if (cortado()) return con(Alcance::sin_relay);
  if (por_directorio && puerto == 0) return con(Alcance::sin_probar);

  std::vector<red::Direccion> destinos;
  if (relay.camino.tipo == protocolo::TipoDeCamino::nombre) {
    destinos = solo_aceptables(red::resolver(relay.camino.nombre, relay.camino.direccion.puerto));
  } else {
    destinos.push_back(relay.camino.direccion);
  }
  if (destinos.empty()) return con(Alcance::sin_relay);

  const auto limite = std::chrono::steady_clock::now() + plazo;

  auto conectado = red::conectar_a_alguna(destinos, plazo, cancelar);
  if (!conectado) return con(Alcance::sin_relay);
  const auto destino_relay = conectado->destino;

  auto config = cifrado::ConfigTls::para_programa();
  if (!config) return con(Alcance::sin_relay);

  relay::ConexionDeConsulta consulta(std::move(conectado->socket), destino_relay, *config, limite);
  if (!consulta.exigir_huella(cifrado::Huella(relay.huella))) return con(Alcance::sin_relay);

  bool abierta = false;
  while (true) {
    std::vector<protocolo::Marco> marcos;
    const auto avance = consulta.avanzar(std::chrono::steady_clock::now(), marcos);
    bool mando = false;

    if (avance == relay::ConexionDeConsulta::Avance::cifrada_recien) {
      if (!consulta.huella_confirmada()) return con(Alcance::sin_relay);
      if (por_directorio) {
        protocolo::HolaEnvuelto hola;
        hola.hola.protocolo_minimo = protocolo::kProtocoloMinimoDelDirectorio;
        hola.hola.protocolo_maximo = protocolo::kProtocoloMinimoDelDirectorio;
        hola.hola.programa = kVersionPrograma;
        consulta.mandar(hola);
        consulta.mandar(protocolo::RelayPedirPrueba{puerto, true, true});
      } else {
        consulta.mandar(protocolo::RelayPedirIp{});
      }
      mando = true;
    }

    for (const auto& marco : marcos) {
      const auto tipo = static_cast<protocolo::TipoMensaje>(marco.tipo);
      if (tipo == protocolo::TipoMensaje::relay_ip) {
        if (por_directorio) return con(Alcance::sin_relay);
        auto mensaje = protocolo::leer_mensaje<protocolo::RelayIp>(gsl::span<const std::uint8_t>(marco.cuerpo));
        if (!mensaje) return con(Alcance::sin_relay);
        resultado.ip_publica = mensaje->ip;
        if (puerto == 0) return con(Alcance::sin_probar);
        consulta.mandar(protocolo::RelayPedirPrueba{puerto, true, true});
        mando = true;
      } else if (tipo == protocolo::TipoMensaje::relay_numero_de_prueba) {
        auto mensaje = protocolo::leer_mensaje<protocolo::RelayNumeroDePrueba>(gsl::span<const std::uint8_t>(marco.cuerpo));
        if (!mensaje || abierta) return con(Alcance::sin_relay);
        abierta = true;
        const auto estado = abrir(mensaje->numero, destino_relay);
        if (!estado) return con(Alcance::no_se_abrio);
        resultado.upnp = *estado;
        consulta.mandar(protocolo::RelayProbar{});
        mando = true;
      } else if (tipo == protocolo::TipoMensaje::relay_resultado_de_prueba) {
        auto mensaje = protocolo::leer_mensaje<protocolo::RelayResultadoDePrueba>(gsl::span<const std::uint8_t>(marco.cuerpo));
        if (!mensaje) return con(Alcance::sin_relay);
        const auto tcp = mensaje->tcp;
        const auto udp = mensaje->udp;
        if (tcp == protocolo::ResultadoDePrueba::anda && udp == protocolo::ResultadoDePrueba::anda) return con(Alcance::responde);
        if (tcp == protocolo::ResultadoDePrueba::misma_red || udp == protocolo::ResultadoDePrueba::misma_red) return con(Alcance::misma_red);
        if (tcp == protocolo::ResultadoDePrueba::demasiadas || udp == protocolo::ResultadoDePrueba::demasiadas) return con(Alcance::demasiadas);
        return con(Alcance::no_responde);
      } else if (tipo == protocolo::TipoMensaje::directorio_negado) {
        const auto negado = protocolo::leer_mensaje<protocolo::DirectorioNegado>(gsl::span<const std::uint8_t>(marco.cuerpo));
        if (!negado) return con(Alcance::sin_relay);
        const auto motivo = negado->motivo;
        if (negado->pedido == protocolo::TipoMensaje::relay_pedir_prueba &&
            motivo == protocolo::MotivoDirectorio::no_permitido) {
          return con(Alcance::misma_red);
        }
        const bool ocupado = motivo == protocolo::MotivoDirectorio::demasiado_rapido ||
                             motivo == protocolo::MotivoDirectorio::demasiados_desde_tu_red ||
                             motivo == protocolo::MotivoDirectorio::bloqueada;
        return con(ocupado ? Alcance::demasiadas : Alcance::sin_relay);
      } else if (tipo == protocolo::TipoMensaje::relay_negado) {
        return con(Alcance::sin_relay);
      }
    }

    if (avance == relay::ConexionDeConsulta::Avance::cortar) return con(Alcance::sin_relay);

    const auto ahora = std::chrono::steady_clock::now();
    if (ahora >= limite) return con(Alcance::sin_relay);

    if (mando || consulta.datos_guardados()) continue;

    auto falta = std::chrono::duration_cast<std::chrono::milliseconds>(limite - ahora);
    if (falta.count() < 0) falta = std::chrono::milliseconds(0);
    const auto espera = red::esperar(consulta.socket(), true, consulta.quiere_escribir(), falta, cancelar);
    if (espera == red::Espera::error) return con(Alcance::sin_relay);
    if (cortado()) return con(Alcance::sin_relay);
  }
}

}
