#include "directory/libro_piezas.h"

#include "common/protocol/caminos.h"
#include "common/protocol/directorio_fichas.h"
#include "common/red/red.h"

#include <vector>

namespace ventrik::directorio {

bool es_direccion_propia(const red::Direccion& origen, gsl::span<const red::Subred> redes) {
  red::Direccion c = origen;
  c.puerto = red::kPuertoRelay;
  const bool rechazada = !protocolo::es_direccion_aceptable(c, protocolo::ReglasDeEnlace{});
  protocolo::ReglasDeEnlace con_redes;
  con_redes.redes = std::vector<red::Subred>(redes.begin(), redes.end());
  con_redes.permitir_esta_pc = true;
  return rechazada && protocolo::es_direccion_aceptable(c, con_redes);
}

Eleccion elegir_camino(const protocolo::FichaAnotada& ficha, const red::Direccion& origen, const DondeEstoy& donde) {
  Eleccion eleccion;
  eleccion.propia = es_direccion_propia(origen, donde.redes);

  if (ficha.relay.has_value()) {
    for (const protocolo::EnlaceDeRelay& enlace : donde.relays_propios) {
      if (enlace.huella == ficha.relay->huella) {
        protocolo::FichaAnotada copia = ficha;
        copia.relay = protocolo::RelayDeFicha{enlace.camino, enlace.huella};
        if (!protocolo::es_ficha_anotada_aceptable(copia, protocolo::ReglasDeEnlace{})) {
          eleccion.negativa = Negativa{protocolo::MotivoDirectorio::ficha_invalida, 0u};
          return eleccion;
        }
        eleccion.relay = *copia.relay;
        protocolo::Camino comprobacion;
        comprobacion.tipo = protocolo::TipoDeCamino::ipv4;
        comprobacion.direccion.ipv4 = 0x7F000001u;
        comprobacion.direccion.puerto = enlace.camino.direccion.puerto;
        eleccion.para_comprobar = comprobacion;
        eleccion.por_relay = true;
        eleccion.relay_propio = true;
        return eleccion;
      }
    }
    if (!protocolo::es_ficha_anotada_aceptable(ficha, protocolo::ReglasDeEnlace{})) {
      eleccion.negativa = Negativa{protocolo::MotivoDirectorio::ficha_invalida, 0u};
      return eleccion;
    }
    if (donde.ip_publica.has_value() && ficha.relay->camino.tipo != protocolo::TipoDeCamino::nombre &&
        red::misma_ip(ficha.relay->camino.direccion, *donde.ip_publica)) {
      eleccion.negativa = Negativa{protocolo::MotivoDirectorio::no_permitido, 600u};
      return eleccion;
    }
    eleccion.relay = *ficha.relay;
    eleccion.para_comprobar = ficha.relay->camino;
    eleccion.por_relay = true;
    return eleccion;
  }

  if (!protocolo::es_ficha_anotada_aceptable(ficha, protocolo::ReglasDeEnlace{})) {
    eleccion.negativa = Negativa{protocolo::MotivoDirectorio::ficha_invalida, 0u};
    return eleccion;
  }
  red::Direccion o = red::normalizada(origen);
  if (o.familia == red::Familia::ipv6) {
    eleccion.negativa = Negativa{protocolo::MotivoDirectorio::ficha_invalida, 0u};
    return eleccion;
  }
  if (eleccion.propia) {
    if (!donde.ip_publica.has_value()) {
      eleccion.negativa = Negativa{protocolo::MotivoDirectorio::no_permitido,
                                   donde.esperando_ip_publica ? 10u : 600u};
      return eleccion;
    }
    red::Direccion directo = *donde.ip_publica;
    directo.puerto = ficha.puerto;
    if (!protocolo::es_direccion_aceptable(directo, protocolo::ReglasDeEnlace{})) {
      eleccion.negativa = Negativa{protocolo::MotivoDirectorio::ficha_invalida, 0u};
      return eleccion;
    }
    eleccion.directo = directo;
    protocolo::Camino comprobacion;
    comprobacion.tipo = protocolo::TipoDeCamino::ipv4;
    comprobacion.direccion = o;
    comprobacion.direccion.puerto = ficha.puerto;
    eleccion.para_comprobar = comprobacion;
    return eleccion;
  }

  red::Direccion directo = o;
  directo.puerto = ficha.puerto;
  if (protocolo::es_direccion_aceptable(directo, protocolo::ReglasDeEnlace{})) {
    eleccion.directo = directo;
    protocolo::Camino comprobacion;
    comprobacion.tipo = protocolo::TipoDeCamino::ipv4;
    comprobacion.direccion = directo;
    eleccion.para_comprobar = comprobacion;
    return eleccion;
  }
  if (red::es_de_red_local(o) && (o.ipv4 >> 16) != 0xA9FEu) {
    eleccion.negativa = Negativa{protocolo::MotivoDirectorio::no_permitido, 60u};
    eleccion.rehacer_redes = true;
    return eleccion;
  }
  eleccion.negativa = Negativa{protocolo::MotivoDirectorio::ficha_invalida, 0u};
  return eleccion;
}

}
