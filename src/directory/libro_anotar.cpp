#include "directory/libro.h"
#include "common/protocol/bytes.h"
#include "common/protocol/caminos.h"
#include "common/protocol/directorio_fichas.h"
#include "common/red/red.h"
#include "server/proteccion.h"
#include <algorithm>
#include <chrono>
#include <utility>

namespace ventrik::directorio {
namespace {
Respuesta negar(protocolo::MotivoDirectorio motivo, std::uint32_t segundos) {
  return protocolo::DirectorioNegado{protocolo::TipoMensaje::directorio_anotar, motivo, segundos};
}
}
Respuesta Libro::anotar(const protocolo::DirectorioAnotar& pedido, const Huella& huella,
                        const red::Direccion& origen, std::uint16_t version,
                        const Eleccion& eleccion, Instante ahora) {
  if (eleccion.negativa) {
    return negar(eleccion.negativa->motivo, eleccion.negativa->segundos);
  }
  protocolo::FichaPublica publica{huella, version, pedido.ficha.ficha, eleccion.directo, eleccion.relay,
                                  pedido.ficha.ms_al_relay};
  if (!protocolo::es_ficha_publica_aceptable(publica, protocolo::ReglasDeEnlace{})) {
    return negar(protocolo::MotivoDirectorio::ficha_invalida, 0);
  }
  protocolo::Escritor escritor;
  protocolo::escribir_ficha_publica(escritor, publica);
  if (!escritor.ok()) {
    return negar(protocolo::MotivoDirectorio::ficha_invalida, 0);
  }
  const std::size_t bytes = escritor.datos().size();
  if (eleccion.propia && eleccion.directo) {
    const auto clave_propia = std::make_pair(red::clave_de_ip(*eleccion.directo), eleccion.directo->puerto);
    const auto it = propias_.find(clave_propia);
    if (it != propias_.end() && it->second != huella) {
      const Anotada* existente = buscar(it->second);
      if (existente != nullptr) {
        if (servidor::clave_de_tope(origen) != servidor::clave_de_tope(existente->origen)) {
          return negar(protocolo::MotivoDirectorio::no_permitido, 600);
        }
      }
    }
  }
  const LugarDeFicha lugar = lugar_de(origen, eleccion.relay);

  auto it_existente = fichas_.find(huella);
  if (it_existente != fichas_.end()) {
    Anotada& a = it_existente->second;
    bool mismo_camino = false;
    if (es_renovacion(huella, origen, pedido.ficha)) {
      if (!a.publica.directo && !eleccion.directo && a.publica.relay && eleccion.relay) {
        const auto& vieja = *a.publica.relay;
        const auto& nueva_ruta = *eleccion.relay;
        mismo_camino = vieja.huella == nueva_ruta.huella && vieja.camino.tipo == nueva_ruta.camino.tipo &&
                       vieja.camino.direccion == nueva_ruta.camino.direccion &&
                       vieja.camino.nombre == nueva_ruta.camino.nombre;
      } else if (a.publica.directo && eleccion.directo && !a.publica.relay && !eleccion.relay) {
        mismo_camino = *a.publica.directo == *eleccion.directo;
      }
    }

    if (mismo_camino) {
      const bool crece = bytes > a.bytes;
      if (crece && a.ya_paso && llenado_.bytes + bytes > opciones_.bytes_de_fichas + a.bytes) {
        return negar(protocolo::MotivoDirectorio::lleno, 600);
      }
      if (crece && !a.ya_paso && llenado_.bytes_pendientes + bytes > opciones_.bytes_de_pendientes + a.bytes) {
        return negar(protocolo::MotivoDirectorio::demasiado_rapido, 60);
      }
      if (lugar.ip != a.lugar.ip || lugar.bloque != a.lugar.bloque) {
        if (auto neg = topes_.mover(a.lugar, lugar, !a.ya_paso)) {
          return negar(neg->motivo, neg->segundos);
        }
      }

      quitar_plazos(huella, a);
      sumar_llenado(a, false);
      a.publica = publica;
      a.clave = pedido.clave;
      a.origen = origen;
      a.lugar = lugar;
      a.relay_anotado = pedido.ficha.relay;
      a.para_comprobar = eleccion.para_comprobar;
      a.por_relay = eleccion.por_relay;
      a.relay_propio = eleccion.relay_propio;
      a.propia = eleccion.propia;
      a.bytes = bytes;
      sumar_llenado(a, true);

      if (a.listada) {
        cambio_ = true;
      }

      if (a.fallas > 0) {
        auto espera = std::chrono::duration_cast<std::chrono::seconds>(a.proxima_comprobacion - ahora);
        if (espera.count() < 0) {
          espera = std::chrono::seconds(0);
        }
        espera = std::max(espera, std::chrono::seconds(60));
        const std::uint32_t espera_seg = static_cast<std::uint32_t>(espera.count());
        a.vence = ahora + espera + std::chrono::seconds(60) + opciones_.margen_de_vencimiento;
        poner_plazos(huella, a);
        return negar(a.por_relay ? protocolo::MotivoDirectorio::no_responde_por_relay
                                 : protocolo::MotivoDirectorio::no_responde_directo,
                     espera_seg);
      }

      a.vence = ahora +
                std::chrono::seconds(a.listada ? opciones_.renovar_listado : opciones_.renovar_pendiente) +
                opciones_.margen_de_vencimiento;
      poner_plazos(huella, a);
      return protocolo::DirectorioAnotado{
          a.listada ? protocolo::EstadoDeAnotacion::listado : protocolo::EstadoDeAnotacion::pendiente,
          static_cast<std::uint16_t>(a.listada ? opciones_.renovar_listado : opciones_.renovar_pendiente),
          a.por_relay ? std::optional<red::Direccion>{} : eleccion.directo};
    }

    sacar(it_existente);
  }

  auto para_admitir = llenado_;
  if (eleccion.propia && eleccion.directo) {
    const auto previa = propias_.find({red::clave_de_ip(*eleccion.directo), eleccion.directo->puerto});
    if (previa != propias_.end() && previa->second != huella) {
      const Anotada* otra = buscar(previa->second);
      if (otra != nullptr && otra->ya_paso) {
        --para_admitir.fichas;
        para_admitir.bytes -= otra->bytes;
      }
    }
  }
  if (auto neg = topes_.admitir(lugar, para_admitir, bytes, ahora)) {
    return negar(neg->motivo, neg->segundos);
  }

  auto it_insertado = fichas_.emplace(huella, Anotada{}).first;
  Anotada& nueva = it_insertado->second;
  nueva.publica = publica;
  nueva.clave = pedido.clave;
  nueva.origen = origen;
  nueva.lugar = lugar;
  nueva.relay_anotado = pedido.ficha.relay;
  nueva.para_comprobar = eleccion.para_comprobar;
  nueva.por_relay = eleccion.por_relay;
  nueva.relay_propio = eleccion.relay_propio;
  nueva.propia = eleccion.propia;
  nueva.bytes = bytes;
  nueva.ya_paso = false;
  nueva.vuelta = ++vueltas_;
  nueva.proxima_comprobacion = ahora;
  nueva.vence = ahora + std::chrono::seconds(opciones_.renovar_pendiente) +
                opciones_.margen_de_vencimiento;
  topes_.sumar(lugar, true);
  sumar_llenado(nueva, true);
  poner_plazos(huella, nueva);

  if (eleccion.propia && eleccion.directo) {
    const auto clave_nueva = std::make_pair(red::clave_de_ip(*eleccion.directo), eleccion.directo->puerto);
    const auto previa = propias_.find(clave_nueva);
    if (previa == propias_.end() || fichas_.find(previa->second) == fichas_.end()) {
      propias_[clave_nueva] = huella;
    }
  }

  return protocolo::DirectorioAnotado{
      protocolo::EstadoDeAnotacion::pendiente,
      static_cast<std::uint16_t>(opciones_.renovar_pendiente),
      eleccion.por_relay ? std::optional<red::Direccion>{} : eleccion.directo};
}
}
