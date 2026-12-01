#include "server/anotaciones.h"

#include "common/protocol/directorio.h"
#include "common/protocol/mensajes.h"
#include "common/version.h"

#include <algorithm>
#include <memory>
#include <utility>

namespace ventrik::servidor {
namespace {
constexpr std::size_t kMaximoDestinos = 16;

struct HolaAlDirectorio {
  static constexpr protocolo::TipoMensaje kTipo = protocolo::TipoMensaje::hola;
  protocolo::Hola hola;
};

void escribir(protocolo::Escritor& escritor, const HolaAlDirectorio& mensaje) {
  protocolo::escribir(escritor, mensaje.hola);
}
}

ConsultaAlDirectorio::ConsultaAlDirectorio(const protocolo::RelayConocido& directorio,
                                           std::vector<red::Direccion> destinos,
                                           const cifrado::ConfigTls& config,
                                           const cifrado::IdentidadServidor& identidad,
                                           PedidoAlDirectorio pedido, Instante ahora)
    : directorio_(directorio),
      destinos_(std::move(destinos)),
      config_(config),
      identidad_(identidad),
      pedido_(std::move(pedido)) {
  if (destinos_.size() > kMaximoDestinos) {
    destinos_.resize(kMaximoDestinos);
  }
  limite_ = ahora + kPlazoDeConsultaAlDirectorio;
  conectar_siguiente(ahora);
}

void ConsultaAlDirectorio::conectar_siguiente(Instante ahora) {
  while (destino_ < destinos_.size()) {
    conectando_ = red::empezar_a_conectar(destinos_[destino_]);
    if (conectando_.valido()) {
      intento_ = ahora;
      return;
    }
    ++destino_;
  }
  terminar(ResultadoDeDirectorio{});
}

void ConsultaAlDirectorio::atender(Instante ahora) {
  if (fase_ == FaseDeDirectorio::terminada) return;
  if (ahora >= limite_) {
    prueba_.cancelar();
    terminar(ResultadoDeDirectorio{});
    return;
  }
  if (fase_ == FaseDeDirectorio::conectando) {
    switch (red::revisar_conexion(conectando_)) {
      case red::Conectando::esperar:
        if (ahora >= intento_ + kPlazoParaConectarAlDirectorio) {
          ++destino_;
          conectar_siguiente(ahora);
        }
        return;
      case red::Conectando::fallo:
        ++destino_;
        conectar_siguiente(ahora);
        return;
      case red::Conectando::listo:
        consulta_ = std::make_unique<relay::ConexionDeConsulta>(std::move(conectando_), destinos_[destino_], config_,
                                                                limite_);
        if (!consulta_->exigir_huella(cifrado::Huella(directorio_.huella))) {
          ResultadoDeDirectorio resultado;
          resultado.estado = protocolo::EstadoDeLista::huella_distinta;
          terminar(resultado);
          return;
        }
        fase_ = FaseDeDirectorio::cifrando;
        break;
    }
  }
  if (fase_ == FaseDeDirectorio::trabajando) {
    if (auto p = prueba_.tomar()) responder(*p);
    if (fase_ == FaseDeDirectorio::terminada) return;
  }
  for (int i = 0; i < 4; ++i) {
    avanzar(ahora);
    if (fase_ == FaseDeDirectorio::terminada) break;
    if (consulta_->por_enviar().empty() && !consulta_->datos_guardados()) break;
  }
}

void ConsultaAlDirectorio::avanzar(Instante ahora) {
  if (!consulta_) return;
  std::vector<protocolo::Marco> marcos;
  const auto avance = consulta_->avanzar(ahora, marcos);
  if (avance == relay::ConexionDeConsulta::Avance::cifrada_recien) {
    if (!consulta_->huella_confirmada()) {
      ResultadoDeDirectorio resultado;
      resultado.estado = protocolo::EstadoDeLista::huella_distinta;
      terminar(resultado);
      return;
    }
    HolaAlDirectorio hola;
    hola.hola.protocolo_minimo = protocolo::kProtocoloMinimoDelDirectorio;
    hola.hola.protocolo_maximo = protocolo::kProtocoloMinimoDelDirectorio;
    hola.hola.programa = kVersionPrograma;
    consulta_->mandar(hola);
    fase_ = FaseDeDirectorio::esperando_bienvenida;
  }
  for (const auto& marco : marcos) {
    leer(marco, ahora);
    if (fase_ == FaseDeDirectorio::terminada) return;
  }
  if (avance == relay::ConexionDeConsulta::Avance::cortar && fase_ != FaseDeDirectorio::terminada) {
    terminar(ResultadoDeDirectorio{});
  }
}

const red::Socket* ConsultaAlDirectorio::socket() const {
  if (consulta_) return &consulta_->socket();
  if (conectando_.valido()) return &conectando_;
  return nullptr;
}

bool ConsultaAlDirectorio::quiere_escribir() const {
  if (fase_ == FaseDeDirectorio::terminada) return false;
  if (fase_ == FaseDeDirectorio::conectando) return conectando_.valido();
  if (consulta_) return consulta_->quiere_escribir() || !consulta_->por_enviar().empty();
  return false;
}

red::Direccion ConsultaAlDirectorio::donde() const {
  if (destino_ < destinos_.size()) return destinos_[destino_];
  return red::Direccion{};
}
}
