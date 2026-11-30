#include "directory/directorio.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <vector>

namespace ventrik::directorio {
namespace {

void tras_comprobar(const TrasComprobar& tras, ContextoDirectorio& contexto, Instante ahora) {
  if (tras.estado == TrasComprobar::Estado::listada) {
    contexto.registro.avisar(EventoDirectorio::listado, tras.origen, ahora);
  } else if (tras.estado == TrasComprobar::Estado::fallo || tras.estado == TrasComprobar::Estado::sacada) {
    contexto.registro.avisar(EventoDirectorio::no_responde, tras.origen, ahora);
    if (!tras.ya_paso && !tras.propia) {
      contar_falla(contexto, tras.origen, ahora);
    }
  }
}

}

void Directorio::empezar_comprobaciones(Instante ahora) {
  const auto ocupadas = comprobaciones_.cuantas();
  if (ocupadas >= opciones_.comprobaciones_a_la_vez) return;

  const auto pedidos = libro_.por_comprobar(ahora, opciones_.comprobaciones_a_la_vez - ocupadas);

  std::optional<ContextoDirectorio> armado;
  auto falla = [&](const Huella& cual) {
    if (!armado) armado.emplace(this->contexto(ahora));
    tras_comprobar(libro_.comprobada(cual, false, ahora), *armado, ahora);
  };

  for (const auto& pedido : pedidos) {
    std::optional<red::Direccion> destino;

    if (pedido.camino.tipo == protocolo::TipoDeCamino::nombre) {
      const auto resueltas =
          resolutor_.buscar(pedido.camino.nombre, pedido.camino.direccion.puerto, pedido.quien, ahora);
      if (!resueltas) {
        if (libro_.esperar_nombre(pedido.huella, ahora)) continue;
        falla(pedido.huella);
        continue;
      }

      const auto casa = donde(ahora);
      const auto afuera = std::find_if(resueltas->begin(), resueltas->end(), [&](const red::Direccion& d) {
        return !casa.ip_publica || !red::misma_ip(d, *casa.ip_publica);
      });
      if (afuera == resueltas->end()) {
        falla(pedido.huella);
        continue;
      }

      destino = *afuera;
      destino->puerto = pedido.camino.direccion.puerto;
    } else {
      destino = pedido.camino.direccion;
    }

    const auto espera = comprobaciones_.espera_para(*destino, pedido, ahora);
    if (espera) {
      libro_.esperar(pedido.huella, *espera);
      continue;
    }

    if (!comprobaciones_.empezar(*destino, pedido, ahora)) {
      falla(pedido.huella);
    }
  }
}

void Directorio::avanzar_comprobaciones(const relay::Listos& listos, Instante ahora) {
  const auto terminadas = comprobaciones_.avanzar(listos, ahora);
  if (terminadas.empty()) return;

  auto armado = this->contexto(ahora);
  for (const auto& terminada : terminadas) {
    tras_comprobar(libro_.comprobada_de(terminada.huella, terminada.bien, ahora, terminada.vuelta), armado, ahora);
  }
}

}
