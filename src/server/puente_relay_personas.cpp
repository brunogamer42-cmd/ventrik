#include "server/puente_relay.h"

#include <algorithm>
#include <utility>

#include "common/cifrado/secreto.h"

namespace ventrik::servidor {

void PuenteRelay::recibir_personas(Instante ahora, const PuedeEntrar& puede_entrar) {
  const auto& anotado = consulta_->anotado();
  auto personas = consulta_->tomar_personas();
  for (const auto& persona : personas) {
    if (!anotado || entregadas_.size() >= std::min(static_cast<std::size_t>(anotado->tope_personas), tope_conexiones_) ||
        entregadas_.count(persona.pase) != 0 || !puede_entrar || !puede_entrar(persona.ip) ||
        !datos_.abrir(destinos_, persona.pase, persona.ip, ahora)) {
      continue;
    }
    entregadas_[persona.pase] = Entregada{persona.ip, false};
  }
}

void PuenteRelay::caida(Instante ahora) {
  const auto& negada = consulta_->negada();
  if (!negada) {
    estado_ = protocolo::EstadoRelay::sin_respuesta;
  } else if (*negada == protocolo::MotivoRelay::lleno) {
    estado_ = protocolo::EstadoRelay::lleno;
  } else {
    estado_ = protocolo::EstadoRelay::rechazado;
  }
  eleccion_.fallo(ahora);
  consulta_.reset();
  olvidar();
}

void PuenteRelay::olvidar() {
  datos_.cerrar();
  destinos_.clear();
  entregadas_.clear();
  numeros_por_relay_.clear();
  for (auto& enviado : enviados_) {
    cifrado::borrar(enviado);
  }
  enviados_.clear();
  pedir_codigos_ = false;
  anotada_ = false;
  ultimo_udp_ = {};
}

void PuenteRelay::mandar_aviso(Instante ahora) {
  if (!anotada_ || !consulta_ || !consulta_->testigo() || !enviar_) {
    return;
  }
  if (ultimo_udp_ != Instante{} && (numeros_por_relay_.empty() || ahora - ultimo_udp_ < kAvisoDelPuente)) {
    return;
  }
  protocolo::ControlUdp testigo{};
  testigo.tipo = protocolo::TipoDeControlUdp::testigo;
  testigo.valor = consulta_->testigo()->testigo;
  protocolo::ControlUdp aviso{};
  aviso.tipo = protocolo::TipoDeControlUdp::aviso;
  auto bytes_testigo = protocolo::armar_control_udp(testigo);
  const auto bytes_aviso = protocolo::armar_control_udp(aviso);
  for (const auto& destino : destinos_) {
    enviar_(destino, bytes_testigo);
    enviar_(destino, bytes_aviso);
  }
  cifrado::borrar(testigo.valor);
  cifrado::borrar(bytes_testigo);
  ultimo_udp_ = ahora;
}

}
