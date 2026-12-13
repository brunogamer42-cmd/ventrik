#include "directory/libro.h"

#include "server/proteccion.h"
#include <algorithm>
#include <chrono>
#include <utility>

namespace ventrik::directorio {
std::vector<PorComprobar> Libro::por_comprobar(Instante ahora, std::size_t cuantos) {
  std::vector<PorComprobar> resultado;
  while (!por_revisar_.empty() && resultado.size() < cuantos && por_revisar_.begin()->first <= ahora) {
    const Huella huella = por_revisar_.begin()->second;
    auto ficha = fichas_.find(huella);
    if (ficha == fichas_.end()) {
      por_revisar_.erase(por_revisar_.begin());
      continue;
    }
    Anotada& a = ficha->second;
    a.comprobando = true;
    resultado.push_back(PorComprobar{huella, a.clave, a.para_comprobar,
                                     servidor::clave_de_tope(a.origen),
                                     a.por_relay, a.relay_propio, a.ya_paso, a.vuelta});
    por_revisar_.erase(por_revisar_.begin());
  }
  return resultado;
}
void Libro::esperar(const Huella& huella, Instante cuando) {
  auto ficha = fichas_.find(huella);
  if (ficha == fichas_.end()) return;
  Anotada& a = ficha->second;
  por_revisar_.erase({a.proxima_comprobacion, huella});
  a.comprobando = false;
  a.proxima_comprobacion = cuando;
  por_revisar_.emplace(cuando, huella);
}
bool Libro::esperar_nombre(const Huella& huella, Instante ahora) {
  auto ficha = fichas_.find(huella);
  if (ficha == fichas_.end()) return false;
  Anotada& a = ficha->second;
  if (a.buscando_nombre_desde == Instante{}) a.buscando_nombre_desde = ahora;
  if (ahora - a.buscando_nombre_desde >= opciones_.plazo_de_un_nombre) return false;
  esperar(huella, ahora + std::chrono::seconds(10));
  return true;
}

TrasComprobar Libro::comprobada(const Huella& huella, bool bien, Instante ahora) {
  return comprobada_de(huella, bien, ahora, 0);
}

TrasComprobar Libro::comprobada_de(const Huella& huella, bool bien, Instante ahora, std::uint64_t vuelta) {
  TrasComprobar resultado;
  auto ficha = fichas_.find(huella);
  if (ficha == fichas_.end()) return resultado;
  Anotada& a = ficha->second;
  if (vuelta != 0 && vuelta != a.vuelta) return resultado;
  por_revisar_.erase({a.proxima_comprobacion, huella});
  resultado.origen = a.origen;
  resultado.por_relay = a.por_relay;
  resultado.propia = a.propia;
  resultado.ya_paso = a.ya_paso;
  a.comprobando = false;
  a.buscando_nombre_desde = Instante{};
  a.ultima_comprobacion = ahora;
  if (bien) {
    a.fallas = 0;
    if (!a.ya_paso) {
      if (a.propia && a.publica.directo && !a.por_relay) {
        const auto clave = std::make_pair(red::clave_de_ip(*a.publica.directo), a.publica.directo->puerto);
        const auto previa = propias_.find(clave);
        if (previa != propias_.end() && previa->second != huella) {
          const auto otra = fichas_.find(previa->second);
          if (otra != fichas_.end()) {
            if (servidor::clave_de_tope(otra->second.origen) != servidor::clave_de_tope(a.origen)) {
              sacar(ficha);
              resultado.estado = TrasComprobar::Estado::sacada;
              return resultado;
            }
            sacar(otra);
          }
        }
        propias_[clave] = huella;
      }
      sumar_llenado(a, false);
      a.ya_paso = true;
      sumar_llenado(a, true);
      topes_.confirmar(a.lugar);
      if (llenado_.fichas > opciones_.fichas || llenado_.bytes > opciones_.bytes_de_fichas) {
        sacar(ficha);
        resultado.ya_paso = true;
        resultado.estado = TrasComprobar::Estado::sacada;
        return resultado;
      }
    }
    a.proxima_comprobacion = ahora + opciones_.comprobar_cada;
    por_revisar_.emplace(a.proxima_comprobacion, huella);
    anotar_nombre(a, ahora);
    if (!a.listada) {
      a.listada = true;
      ++listadas_;
      cambio_ = true;
      resultado.estado = TrasComprobar::Estado::listada;
    } else {
      resultado.estado = TrasComprobar::Estado::nada;
    }
    return resultado;
  }
  if (!a.ya_paso) {
    if (a.por_relay || ++a.fallas >= opciones_.fallas_para_sacar) {
      if (!a.propia) topes_.castigar(servidor::clave_de_tope(a.origen), ahora);
      sacar(ficha);
      resultado.estado = TrasComprobar::Estado::sacada;
      return resultado;
    }
    a.proxima_comprobacion = ahora + opciones_.entre_comprobaciones * static_cast<std::chrono::seconds::rep>(a.fallas);
    por_revisar_.emplace(a.proxima_comprobacion, huella);
    resultado.estado = TrasComprobar::Estado::fallo;
    return resultado;
  }
  if (a.listada) {
    a.listada = false;
    --listadas_;
    cambio_ = true;
  }
  ++a.fallas;
  auto espera = std::min(std::chrono::minutes(1 << std::min<std::size_t>(a.fallas - 1, 4)),
                         opciones_.comprobar_cada);
  a.proxima_comprobacion = ahora + espera;
  por_revisar_.emplace(a.proxima_comprobacion, huella);
  resultado.estado = TrasComprobar::Estado::fallo;
  return resultado;
}

std::vector<NombreConocido> Libro::soltar_nombres() {
  std::vector<NombreConocido> nombres = std::move(nombres_pendientes_);
  nombres_pendientes_.clear();
  return nombres;
}
void Libro::anotar_nombre(Anotada& a, Instante ahora) {
  const std::string& nombre = a.publica.ficha.nombre;
  if (a.nombre_guardado != Instante{} && nombre == a.ultimo_nombre) {
    if (ahora - a.nombre_guardado >= std::chrono::hours(24)) {
      nombres_pendientes_.push_back({nombre, a.publica.huella});
      a.ultimo_nombre = nombre;
      a.nombre_guardado = ahora;
    }
    return;
  }
  if (a.nombre_guardado == Instante{} || ahora - a.nombre_guardado >= std::chrono::hours(24)) {
    auto ip = servidor::clave_de_tope(a.origen);
    auto it = nombres_por_ip_.find(ip);
    if (it == nombres_por_ip_.end()) {
      if (nombres_por_ip_.size() >= kMaximoIpsDeTopes) {
        auto viejo = std::min_element(nombres_por_ip_.begin(), nombres_por_ip_.end(),
                                      [](const auto& x, const auto& y) { return x.second.first < y.second.first; });
        nombres_por_ip_.erase(viejo);
      }
      it = nombres_por_ip_.emplace(ip, std::make_pair(ahora, std::size_t{0})).first;
    } else if (ahora - it->second.first >= std::chrono::hours(24)) {
      it->second = {ahora, 0};
    }
    if (it->second.second < opciones_.nombres_nuevos_por_ip_por_dia) {
      ++it->second.second;
      nombres_pendientes_.push_back({nombre, a.publica.huella});
      a.ultimo_nombre = nombre;
      a.nombre_guardado = ahora;
    }
  }
}
}
