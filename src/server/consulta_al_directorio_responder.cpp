#include "server/anotaciones.h"

#include "common/protocol/directorio.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/mensajes.h"
#include "common/protocol/pedidos.h"
#include <utility>

namespace ventrik::servidor {

void ConsultaAlDirectorio::leer(const protocolo::Marco& marco, Instante) {
  if (fase_ == FaseDeDirectorio::cifrando || fase_ == FaseDeDirectorio::terminada) return;
  const auto leido = leer_del_directorio(fase_, pedido_.tarea, marco, pings_);
  switch (leido.que) {
    case LeidoDelDirectorio::Que::nada: break;
    case LeidoDelDirectorio::Que::bienvenida: fase_ = FaseDeDirectorio::esperando_desafio; break;
    case LeidoDelDirectorio::Que::desafio:
      desafio_ = leido.desafio;
      if (pedido_.tarea == TareaDeDirectorio::baja || pedido_.sin_prueba || desafio_.dificultad == 0) {
        responder(0);
      } else if (desafio_.dificultad > protocolo::kMaximaDificultadAceptada) {
        terminar(ResultadoDeDirectorio{protocolo::EstadoDeLista::dificultad_alta, std::nullopt, 0});
      } else if (pedido_.puede_calcular) {
        if (prueba_.empezar(desafio_, directorio_.huella)) {
          calculo_ = true;
          fase_ = FaseDeDirectorio::trabajando;
        } else {
          terminar(ResultadoDeDirectorio{});
        }
      } else {
        terminar(ResultadoDeDirectorio{protocolo::EstadoDeLista::esperando, std::nullopt, 0});
      }
      break;
    case LeidoDelDirectorio::Que::contestar_ping:
      if (pings_ < kMaximoPingsDelDirectorio) {
        ++pings_;
        protocolo::Pong pong;
        pong.marca = leido.marca;
        consulta_->mandar(pong);
      }
      break;
    case LeidoDelDirectorio::Que::terminado: terminar(leido.resultado); break;
    case LeidoDelDirectorio::Que::cortar: terminar(ResultadoDeDirectorio{}); break;
  }
}

void ConsultaAlDirectorio::responder(std::uint64_t prueba) {
  const auto etiqueta = pedido_.tarea == TareaDeDirectorio::anotar ? protocolo::kEtiquetaDirectorio : protocolo::kEtiquetaBajaDirectorio;
  const auto firma = identidad_.firmante().firmar(protocolo::lo_que_se_firma(etiqueta, directorio_.huella, desafio_.desafio));
  if (!firma) {
    terminar(ResultadoDeDirectorio{});
    return;
  }
  if (pedido_.tarea == TareaDeDirectorio::anotar) {
    protocolo::DirectorioAnotar m;
    m.clave = identidad_.firmante().publica();
    m.firma = *firma;
    m.prueba_de_trabajo = prueba;
    m.ficha = pedido_.ficha;
    consulta_->mandar(m);
    mando_ = true;
  } else {
    protocolo::DirectorioBaja m;
    m.clave = identidad_.firmante().publica();
    m.firma = *firma;
    consulta_->mandar(m);
  }
  fase_ = FaseDeDirectorio::esperando_respuesta;
}

void ConsultaAlDirectorio::terminar(ResultadoDeDirectorio resultado) {
  resultado_ = std::move(resultado);
  fase_ = FaseDeDirectorio::terminada;
  prueba_.cancelar();
  if (consulta_) { consulta_->despedir(); }
}

}
