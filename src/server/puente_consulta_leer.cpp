#include "server/puente_consulta.h"

#include <vector>

namespace ventrik::servidor {

void ConsultaAlRelay::avanzar(Instante ahora) {
  std::vector<protocolo::Marco> marcos;
  const auto avance = consulta_->avanzar(ahora, marcos);
  if (avance == relay::ConexionDeConsulta::Avance::cifrada_recien) {
    if (!consulta_->huella_confirmada()) {
      caer();
      return;
    }
    fase_ = Fase::esperando_desafio;
  }
  for (const auto& marco : marcos) {
    leer(marco, ahora);
    if (fase_ == Fase::caida) {
      return;
    }
  }
  if (avance == relay::ConexionDeConsulta::Avance::cortar) {
    caer();
  }
}

void ConsultaAlRelay::trabajar(Instante) {
  if (fase_ != Fase::trabajando || !desafio_) {
    return;
  }
  auto prueba = probar_tanda(*desafio_, identidad_.huella().bytes(), siguiente_, kIntentosPorVuelta);
  if (!prueba) {
    return;
  }
  auto anotar = armar_anotar(identidad_, relay_.huella, *desafio_, *prueba);
  if (!anotar) {
    caer();
    return;
  }
  consulta_->mandar(*anotar);
  fase_ = Fase::esperando_anotado;
}

void ConsultaAlRelay::leer(const protocolo::Marco& marco, Instante ahora) {
  const auto tipo = static_cast<protocolo::TipoMensaje>(marco.tipo);
  if (fase_ == Fase::cifrando ||
      !protocolo::permitido_en_consultas(tipo, protocolo::LadoDeConsulta::relay, fase_ == Fase::anotada)) {
    caer();
    return;
  }
  switch (tipo) {
    case protocolo::TipoMensaje::relay_desafio: {
      const auto m = protocolo::leer_mensaje<protocolo::RelayDesafio>(gsl::span<const std::uint8_t>(marco.cuerpo));
      if (!m) {
        caer();
        return;
      }
      if (fase_ != Fase::esperando_desafio || m->dificultad > protocolo::kDificultadMaxima) {
        caer();
        return;
      }
      desafio_ = *m;
      siguiente_ = 0;
      fase_ = Fase::trabajando;
      break;
    }
    case protocolo::TipoMensaje::relay_anotado: {
      const auto m = protocolo::leer_mensaje<protocolo::RelayAnotado>(gsl::span<const std::uint8_t>(marco.cuerpo));
      if (!m) {
        caer();
        return;
      }
      if (fase_ != Fase::esperando_anotado) {
        caer();
        return;
      }
      anotado_ = *m;
      desafio_.reset();
      fase_ = Fase::anotada;
      ping_mandado_ = ahora;
      break;
    }
    case protocolo::TipoMensaje::relay_testigo: {
      const auto m = protocolo::leer_mensaje<protocolo::RelayTestigo>(gsl::span<const std::uint8_t>(marco.cuerpo));
      if (!m) {
        caer();
        return;
      }
      testigo_ = *m;
      break;
    }
    case protocolo::TipoMensaje::relay_persona_nueva: {
      const auto m = protocolo::leer_mensaje<protocolo::RelayPersonaNueva>(gsl::span<const std::uint8_t>(marco.cuerpo));
      if (!m) {
        caer();
        return;
      }
      if (personas_.size() < kPersonasEnEspera) {
        personas_.push_back(*m);
      }
      break;
    }
    case protocolo::TipoMensaje::relay_negado: {
      const auto m = protocolo::leer_mensaje<protocolo::RelayNegado>(gsl::span<const std::uint8_t>(marco.cuerpo));
      if (!m) {
        caer();
        return;
      }
      if (m->pedido == protocolo::TipoMensaje::relay_anotar &&
          m->motivo == protocolo::MotivoRelay::prueba_de_trabajo &&
          fase_ == Fase::esperando_anotado) {
        fase_ = Fase::esperando_desafio;
      } else if (!(fase_ == Fase::anotada && m->pedido != protocolo::TipoMensaje::relay_anotar)) {
        negada_ = m->motivo;
        caer();
      }
      break;
    }
    case protocolo::TipoMensaje::ping: {
      const auto m = protocolo::leer_mensaje<protocolo::Ping>(gsl::span<const std::uint8_t>(marco.cuerpo));
      if (!m) {
        caer();
        return;
      }
      protocolo::Pong pong;
      pong.marca = m->marca;
      consulta_->mandar(pong);
      break;
    }
    case protocolo::TipoMensaje::pong: {
      const auto m = protocolo::leer_mensaje<protocolo::Pong>(gsl::span<const std::uint8_t>(marco.cuerpo));
      if (m && marca_ping_ != 0 && m->marca == marca_ping_) {
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(ahora - ping_mandado_).count();
        ms_al_relay_ = ms >= 0 && ms <= protocolo::kMaximoMsAlRelay ? static_cast<std::uint16_t>(ms) : protocolo::kSinMedir;
      }
      break;
    }
    default:
      break;
  }
}

}
