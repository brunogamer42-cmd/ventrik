#include "directory/libro.h"

#include "common/protocol/directorio.h"
#include "common/red/red.h"
#include "server/proteccion.h"

#include <algorithm>
#include <utility>

namespace ventrik::directorio {

Libro::Libro(const OpcionesDirectorio& opciones, Instante arranque)
    : opciones_(opciones),
      sin_lista_hasta_(arranque + opciones.sin_lista_al_arrancar),
      topes_(opciones, arranque) {}

std::uint8_t Libro::dificultad(Instante ahora) const {
  if (ahora < sin_lista_hasta_) {
    return 0;
  }
  const std::size_t mil_fichas = llenado_.fichas * 1000 / std::max<std::size_t>(opciones_.fichas, 1);
  const std::size_t mil_bytes = llenado_.bytes * 1000 / std::max<std::size_t>(opciones_.bytes_de_fichas, 1);
  const std::size_t mil = std::max(mil_fichas, mil_bytes);
  const auto dificultad_alta = static_cast<std::size_t>(opciones_.dificultad_alta);
  const auto dificultad_normal = static_cast<std::size_t>(opciones_.dificultad);
  const auto maxima = static_cast<std::size_t>(protocolo::kMaximaDificultadAceptada);
  if (mil >= static_cast<std::size_t>(opciones_.muy_lleno_por_mil)) {
    return static_cast<std::uint8_t>(std::min(dificultad_alta, maxima));
  }
  if (mil >= static_cast<std::size_t>(opciones_.casi_lleno_por_mil)) {
    return static_cast<std::uint8_t>(std::min(dificultad_normal, maxima));
  }
  return 0;
}

Instante Libro::sin_lista_hasta() const {
  return sin_lista_hasta_;
}

bool Libro::es_renovacion(const Huella& huella, const red::Direccion& origen,
                          const protocolo::FichaAnotada& ficha) const {
  const auto it = fichas_.find(huella);
  if (it == fichas_.end()) {
    return false;
  }
  const Anotada& a = it->second;
  if (ficha.relay && a.relay_anotado) {
    return clave_de_relay(*ficha.relay) == clave_de_relay(*a.relay_anotado);
  }
  if (!ficha.relay && !a.relay_anotado) {
    return servidor::clave_de_tope(origen) == servidor::clave_de_tope(a.origen);
  }
  return false;
}

bool Libro::dar_de_baja(const Huella& huella) {
  const auto it = fichas_.find(huella);
  if (it == fichas_.end()) {
    return false;
  }
  sacar(it);
  return true;
}

std::size_t Libro::cuantas() const {
  return fichas_.size();
}

std::size_t Libro::listadas() const {
  return listadas_;
}

const Llenado& Libro::llenado() const {
  return llenado_;
}

bool Libro::tiene_ip(const red::Direccion& origen) const {
  return topes_.tiene(servidor::clave_de_tope(origen));
}

const Anotada* Libro::buscar(const Huella& huella) const {
  const auto it = fichas_.find(huella);
  return it == fichas_.end() ? nullptr : &it->second;
}

void Libro::sacar(std::map<Huella, Anotada>::iterator cual) {
  Anotada& a = cual->second;
  quitar_plazos(cual->first, a);
  topes_.restar(a.lugar, !a.ya_paso);
  sumar_llenado(a, false);
  if (a.listada) {
    --listadas_;
    cambio_ = true;
  }
  if (a.propia && a.publica.directo && !a.por_relay) {
    const auto clave = std::make_pair(red::clave_de_ip(*a.publica.directo), a.publica.directo->puerto);
    const auto it = propias_.find(clave);
    if (it != propias_.end() && it->second == cual->first) {
      propias_.erase(it);
      for (const auto& [otra, ficha] : fichas_) {
        if (otra != cual->first && ficha.propia && !ficha.por_relay && ficha.publica.directo &&
            std::make_pair(red::clave_de_ip(*ficha.publica.directo), ficha.publica.directo->puerto) == clave) {
          propias_[clave] = otra;
          break;
        }
      }
    }
  }
  fichas_.erase(cual);
}

void Libro::sumar_llenado(const Anotada& anotada, bool mas) {
  if (anotada.ya_paso) {
    if (mas) {
      ++llenado_.fichas;
      llenado_.bytes += anotada.bytes;
    } else {
      if (llenado_.fichas > 0) {
        --llenado_.fichas;
      }
      if (llenado_.bytes >= anotada.bytes) {
        llenado_.bytes -= anotada.bytes;
      }
    }
  } else {
    if (mas) {
      ++llenado_.pendientes;
      llenado_.bytes_pendientes += anotada.bytes;
    } else {
      if (llenado_.pendientes > 0) {
        --llenado_.pendientes;
      }
      if (llenado_.bytes_pendientes >= anotada.bytes) {
        llenado_.bytes_pendientes -= anotada.bytes;
      }
    }
  }
}

void Libro::poner_plazos(const Huella& huella, const Anotada& anotada) {
  por_vencer_.insert({anotada.vence, huella});
  if (!anotada.comprobando) {
    por_revisar_.insert({anotada.proxima_comprobacion, huella});
  }
}

void Libro::quitar_plazos(const Huella& huella, const Anotada& anotada) {
  por_vencer_.erase({anotada.vence, huella});
  por_revisar_.erase({anotada.proxima_comprobacion, huella});
}

}
