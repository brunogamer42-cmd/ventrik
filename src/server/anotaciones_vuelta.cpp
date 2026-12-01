#include "server/anotaciones.h"
#include <algorithm>
#include <utility>
#include <vector>
namespace ventrik::servidor {
namespace {
void aplicar_sin_consulta(EstadoDeDirectorio& estado, TareaDeDirectorio tarea,
                          const std::optional<protocolo::FichaAnotada>& mandando, Instante ahora,
                          std::vector<AvisoDeLista>& avisos, bool& cambio) {
  if (aplicar(estado, tarea, ResultadoDeDirectorio{}, mandando, false, ahora)) {
    avisos.push_back(AvisoDeLista{estado.visible, red::Direccion{}});
    cambio = true;
  }
}
}
void AnotacionesEnDirectorios::atender(Instante ahora) {
  if (consulta_) {
    consulta_->atender(ahora);
    if (consulta_->fase() == FaseDeDirectorio::terminada) {
      terminar(ahora);
    }
    return;
  }
  if (resolviendo_) {
    auto* estado = buscar(*resolviendo_);
    if (!estado) {
      eleccion_.cerrar();
      resolviendo_.reset();
      en_curso_.reset();
      return;
    }
    if (auto elegido = eleccion_.siguiente(ahora)) {
      if (estado->directorio.camino.tipo == protocolo::TipoDeCamino::nombre) {
        auto& direcciones = elegido->first;
        direcciones.erase(std::remove_if(direcciones.begin(), direcciones.end(), [](const red::Direccion& d) {
          return !protocolo::es_direccion_aceptable(d, protocolo::ReglasDeEnlace{});
        }), direcciones.end());
      }
      if (elegido->first.empty()) {
        aplicar_sin_consulta(*estado, tarea_, mandando_, ahora, avisos_, cambio_);
        eleccion_.cerrar();
        resolviendo_.reset();
        en_curso_.reset();
      } else {
        empezar(*estado, tarea_, std::move(elegido->first), ahora);
        resolviendo_.reset();
      }
    } else if (eleccion_.cuando() > ahora || ahora - resolviendo_desde_ >= kPlazoParaConectarAlDirectorio) {
      aplicar_sin_consulta(*estado, tarea_, mandando_, ahora, avisos_, cambio_);
      eleccion_.cerrar();
      resolviendo_.reset();
      en_curso_.reset();
    }
    return;
  }
  EstadoDeDirectorio* elegido = nullptr;
  Instante mejor = Instante::max();
  for (auto& estado : estados_) {
    const auto toca = que_toca(estado, ficha_);
    if (toca.cuando <= ahora && toca.cuando < mejor) {
      mejor = toca.cuando;
      elegido = &estado;
    }
  }
  if (!elegido) {
    return;
  }

  const auto toca = que_toca(*elegido, ficha_);
  tarea_ = toca.tarea;
  mandando_ = tarea_ == TareaDeDirectorio::anotar ? ficha_.ficha : std::nullopt;
  if (elegido->ultimo_final == protocolo::EstadoDeLista::esperando && !elegido->mandada &&
      elegido->visible.estado != protocolo::EstadoDeLista::anotando) {
    elegido->visible.estado = protocolo::EstadoDeLista::anotando;
    elegido->visible.motivo.reset();
    elegido->visible.segundos = 0;
    cambio_ = true;
  }
  en_curso_ = elegido->directorio.huella;
  resolviendo_ = elegido->directorio.huella;
  resolviendo_desde_ = ahora;
  eleccion_.empezar({elegido->directorio}, ahora);
}

void AnotacionesEnDirectorios::empezar(EstadoDeDirectorio& estado, TareaDeDirectorio tarea,
                                       std::vector<red::Direccion> destinos, Instante ahora) {
  if (!tls_ || !identidad_) {
    aplicar_sin_consulta(estado, tarea, mandando_, ahora, avisos_, cambio_);
    eleccion_.cerrar();
    resolviendo_.reset();
    en_curso_.reset();
    return;
  }

  PedidoAlDirectorio pedido;
  pedido.tarea = tarea;
  pedido.ficha = mandando_ ? *mandando_ : protocolo::FichaAnotada{};
  pedido.sin_prueba = tarea == TareaDeDirectorio::baja || (mandando_ && es_renovacion(estado, *mandando_));
  pedido.puede_calcular = puede_calcular(estado, ahora);

  consulta_ = std::make_unique<ConsultaAlDirectorio>(estado.directorio, std::move(destinos), *tls_, *identidad_,
                                                     std::move(pedido), ahora);
  en_curso_ = estado.directorio.huella;
}

void AnotacionesEnDirectorios::terminar(Instante ahora) {
  const auto resultado = consulta_->resultado();
  const auto donde = consulta_->donde();
  const bool calculo = consulta_->calculo();

  auto* estado = en_curso_ ? buscar(*en_curso_) : nullptr;

  if (estado) {
    const bool cambio = aplicar(*estado, tarea_, resultado, mandando_, calculo, ahora);
    if (tarea_ == TareaDeDirectorio::anotar && consulta_->mando() &&
        resultado.estado == protocolo::EstadoDeLista::sin_respuesta) {
      estado->mandada = mandando_;
    }
    if (cambio) {
      avisos_.push_back(AvisoDeLista{estado->visible, donde});
      cambio_ = true;
    }

    if (tarea_ == TareaDeDirectorio::anotar &&
        (resultado.estado == protocolo::EstadoDeLista::listado ||
         resultado.estado == protocolo::EstadoDeLista::pendiente ||
         resultado.estado == protocolo::EstadoDeLista::negado)) {
      estado->contactado = donde;
      estado->contactado_en = ahora;
      estado->destinos = consulta_->destinos();
    }

    if (tarea_ == TareaDeDirectorio::baja && estado->quitado && !estado->mandada) {
      auto it = std::find_if(estados_.begin(), estados_.end(),
                             [&](const EstadoDeDirectorio& e) { return e.directorio.huella == estado->directorio.huella; });
      if (it != estados_.end()) {
        estados_.erase(it);
      }
    }
  }

  if (resultado.estado != protocolo::EstadoDeLista::sin_respuesta) {
    eleccion_.anda();
  }

  consulta_.reset();
  en_curso_.reset();
  resolviendo_.reset();
}

}
