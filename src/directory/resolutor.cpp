#include "directory/resolutor.h"
#include "common/protocol/caminos.h"
#include <algorithm>
#include <windows.h>

namespace ventrik::directorio {

Resolutor::Resolutor(Resolver resolver)
    : resolver_(std::move(resolver)),
      hilo_(&Resolutor::trabajar, this) {}

Resolutor::~Resolutor() {
  {
    std::lock_guard<std::mutex> lock(candado_);
    terminar_ = true;
  }
  hay_trabajo_.notify_all();
  hilo_.join();
}

void Resolutor::fijar(const std::string& nombre, std::uint16_t puerto) {
  {
    std::lock_guard<std::mutex> lock(candado_);
    encolar({nombre, puerto}, red::ClaveDeIp{}, true);
  }
  hay_trabajo_.notify_one();
}

std::optional<std::vector<red::Direccion>> Resolutor::buscar(const std::string& nombre, std::uint16_t puerto,
                                                              const red::ClaveDeIp& quien, Instante ahora) {
  std::vector<red::Direccion> respuesta;
  bool tiene_respuesta = false;
  {
    std::lock_guard<std::mutex> lock(candado_);
    Pedido pedido{nombre, puerto};
    auto it = guardados_.find(pedido);
    if (it != guardados_.end() && it->second.listo) {
      respuesta = it->second.direcciones;
      tiene_respuesta = true;
      if (ahora < it->second.vence) {
        return respuesta;
      }
    }
    bool fijo = (it != guardados_.end()) ? it->second.fijo : false;
    encolar(pedido, quien, fijo);
  }
  hay_trabajo_.notify_one();
  if (tiene_respuesta) {
    return respuesta;
  }
  return std::nullopt;
}

void Resolutor::encolar(const Pedido& pedido, const red::ClaveDeIp& quien, bool fijo) {
  auto it = guardados_.find(pedido);
  if (it != guardados_.end() && it->second.buscando) {
    if (fijo) {
      it->second.fijo = true;
    }
    return;
  }
  if (!fijo) {
    const std::size_t comunes = static_cast<std::size_t>(std::count_if(cola_.begin(), cola_.end(),
      [](const EnCola& e) { return !e.fijo; }));
    if (comunes >= kMaximoNombresEnCola) {
      return;
    }
    if (en_cola_por_ip_.find(quien) != en_cola_por_ip_.end()) {
      return;
    }
  }
  if (it == guardados_.end() && guardados_.size() >= kMaximoNombresGuardados) {
    auto borrar = guardados_.end();
    for (auto jt = guardados_.begin(); jt != guardados_.end(); ++jt) {
      if (!jt->second.buscando && !jt->second.fijo) {
        if (borrar == guardados_.end() || jt->second.vence < borrar->second.vence) {
          borrar = jt;
        }
      }
    }
    if (borrar == guardados_.end()) {
      if (!fijo) {
        return;
      }
    } else {
      guardados_.erase(borrar);
    }
  }
  auto& r = guardados_[pedido];
  r.buscando = true;
  r.fijo = r.fijo || fijo;
  if (fijo) {
    cola_.push_front({pedido, quien, true});
  } else {
    cola_.push_back({pedido, quien, false});
    ++en_cola_por_ip_[quien];
  }
}

void Resolutor::trabajar() {
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
  std::unique_lock<std::mutex> lock(candado_);
  for (;;) {
    hay_trabajo_.wait(lock, [this] { return terminar_ || !cola_.empty(); });
    if (terminar_) {
      return;
    }
    EnCola actual = std::move(cola_.front());
    cola_.pop_front();
    if (!actual.fijo) {
      auto it = en_cola_por_ip_.find(actual.quien);
      if (it != en_cola_por_ip_.end()) {
        --it->second;
        if (it->second == 0u) {
          en_cola_por_ip_.erase(it);
        }
      }
    }
    lock.unlock();
    std::vector<red::Direccion> resultado;
    try {
      resultado = resolver_(actual.pedido.first, actual.pedido.second);
    } catch (...) {
      resultado.clear();
    }
    resultado.erase(std::remove_if(resultado.begin(), resultado.end(), [](const red::Direccion& d) {
      return d.familia != red::Familia::ipv4 || !protocolo::es_direccion_aceptable(d, protocolo::ReglasDeEnlace{});
    }), resultado.end());
    const auto fin = Reloj::now();
    lock.lock();
    auto& entrada = guardados_[actual.pedido];
    const bool vacio = resultado.empty();
    if (!vacio || entrada.direcciones.empty()) {
      entrada.direcciones = std::move(resultado);
    }
    entrada.listo = true;
    entrada.buscando = false;
    entrada.vence = fin + (vacio ? kDuraUnNombreFallido : kDuraUnNombre);
  }
}

}
