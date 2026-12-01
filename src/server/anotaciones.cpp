#include "server/anotaciones.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace ventrik::servidor {

EstadoDeDirectorio* AnotacionesEnDirectorios::buscar(const cifrado::Huella::Bytes& huella) {
  auto it = std::find_if(estados_.begin(), estados_.end(),
                         [&huella](const EstadoDeDirectorio& estado) {
                           return estado.directorio.huella == huella;
                         });
  return it != estados_.end() ? &(*it) : nullptr;
}

void AnotacionesEnDirectorios::poner(std::vector<protocolo::RelayConocido> directorios,
                                     const cifrado::IdentidadServidor& identidad, Instante ahora) {
  identidad_ = &identidad;
  if (!directorios.empty() && !tls_) {
    tls_ = cifrado::ConfigTls::para_programa();
  }

  std::vector<protocolo::RelayConocido> recortados;
  recortados.reserve(std::min(directorios.size(), protocolo::kMaximoEstadosDeLista));
  for (const auto& directorio : directorios) {
    if (recortados.size() >= protocolo::kMaximoEstadosDeLista) break;
    if (std::find_if(recortados.begin(), recortados.end(),
                     [&directorio](const protocolo::RelayConocido& d) { return d.huella == directorio.huella; }) == recortados.end()) {
      recortados.push_back(directorio);
    }
  }

  if (en_curso_ && tarea_ == TareaDeDirectorio::anotar &&
      (!consulta_ || consulta_->fase() != FaseDeDirectorio::esperando_respuesta) &&
      std::none_of(recortados.begin(), recortados.end(),
                   [this](const protocolo::RelayConocido& d) { return d.huella == *en_curso_; })) {
    cerrar();
  }
  std::vector<EstadoDeDirectorio> nuevo;
  nuevo.reserve(estados_.size() + recortados.size());
  for (const auto& directorio : recortados) {
    auto it = std::find_if(estados_.begin(), estados_.end(),
                           [&directorio](const EstadoDeDirectorio& estado) { return estado.directorio.huella == directorio.huella; });
    if (it != estados_.end()) {
      EstadoDeDirectorio estado = std::move(*it);
      if (estado.quitado) cambio_ = true;
      estado.directorio = directorio;
      estado.quitado = false;
      nuevo.push_back(std::move(estado));
    } else {
      EstadoDeDirectorio estado;
      estado.directorio = directorio;
      estado.proxima = ahora;
      estado.visible.huella = directorio.huella;
      nuevo.push_back(std::move(estado));
      cambio_ = true;
    }
  }
  for (auto& estado : estados_) {
    auto esta = std::find_if(recortados.begin(), recortados.end(),
                             [&estado](const protocolo::RelayConocido& d) { return d.huella == estado.directorio.huella; });
    if (esta != recortados.end()) continue;
    if (estado.mandada || (en_curso_ && *en_curso_ == estado.directorio.huella) ||
        (resolviendo_ && *resolviendo_ == estado.directorio.huella)) {
      if (!estado.quitado) { estado.quitado = true; cambio_ = true; }
      nuevo.push_back(std::move(estado));
    } else {
      cambio_ = true;
    }
  }
  acotar_quitados(nuevo);
  estados_ = std::move(nuevo);
}

void AnotacionesEnDirectorios::poner_ficha(FichaArmada ficha) {
  ficha_ = std::move(ficha);
  if (en_curso_ && tarea_ == TareaDeDirectorio::anotar && mandando_ &&
      (!ficha_.ficha || mandando_->relay.has_value() != ficha_.ficha->relay.has_value())) {
    if (consulta_ && consulta_->mando()) {
      if (auto* previo = buscar(*en_curso_)) {
        previo->mandada = mandando_;
      }
    }
    cerrar();
  }
  for (auto& estado : estados_) {
    if (estado.quitado) {
      continue;
    }
    estado.cambiada = estado.mandada && (!ficha_.ficha || !misma_ficha_sin_ms(*estado.mandada, *ficha_.ficha));
    if (!ficha_.ficha && !estado.mandada && estado.visible.estado != ficha_.si_no_hay) {
      estado.visible.estado = ficha_.si_no_hay;
      estado.visible.motivo.reset();
      estado.visible.segundos = 0;
      cambio_ = true;
    }
  }
}

std::vector<const red::Socket*> AnotacionesEnDirectorios::para_leer() const {
  if (consulta_ && consulta_->fase() != FaseDeDirectorio::conectando && consulta_->socket() != nullptr) {
    return {consulta_->socket()};
  }
  return {};
}

std::vector<const red::Socket*> AnotacionesEnDirectorios::para_escribir() const {
  if (consulta_ && consulta_->quiere_escribir() && consulta_->socket() != nullptr) {
    return {consulta_->socket()};
  }
  return {};
}

std::vector<DirectorioActivo> AnotacionesEnDirectorios::activos(Instante ahora) const {
  std::vector<DirectorioActivo> resultado;
  if (!ficha_.ficha) {
    return resultado;
  }
  for (const auto& estado : estados_) {
    if (estado.quitado) {
      continue;
    }
    const bool en_consulta = en_curso_ && *en_curso_ == estado.directorio.huella && consulta_;
    if (!en_consulta && !(estado.contactado && ahora - estado.contactado_en <= kVentanaDeComprobacion)) {
      continue;
    }
    for (const auto& ip : en_consulta ? consulta_->destinos() : estado.destinos) {
      resultado.push_back({estado.directorio.huella, ip});
    }
  }
  return resultado;
}

std::vector<protocolo::EstadoEnDirectorio> AnotacionesEnDirectorios::estados() const {
  std::vector<protocolo::EstadoEnDirectorio> resultado;
  resultado.reserve(std::min(estados_.size(), protocolo::kMaximoEstadosDeLista));
  for (const auto& estado : estados_) {
    if (resultado.size() >= protocolo::kMaximoEstadosDeLista) {
      break;
    }
    if (!estado.quitado) {
      resultado.push_back(estado.visible);
    }
  }
  return resultado;
}

bool AnotacionesEnDirectorios::tomar_cambio() {
  bool cambio = cambio_;
  cambio_ = false;
  return cambio;
}

std::vector<AvisoDeLista> AnotacionesEnDirectorios::tomar_avisos() {
  return std::exchange(avisos_, {});
}

void AnotacionesEnDirectorios::cerrar() {
  consulta_.reset();
  en_curso_.reset();
  resolviendo_.reset();
  eleccion_.cerrar();
}

}
