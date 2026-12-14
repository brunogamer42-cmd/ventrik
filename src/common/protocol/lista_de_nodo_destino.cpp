#include "common/protocol/lista_de_nodo.h"
#include "common/protocol/libreta_nodos.h"
#include <cstddef>
#include <cstdint>
#include <string>

namespace ventrik::protocolo {

namespace {

red::ClaveDeIp ip_de(const red::Direccion& direccion) {
  const auto normal = red::normalizada(direccion);
  auto clave = red::clave_de_ip(normal);
  if (normal.familia == red::Familia::ipv6) {
    for (std::size_t i = 8; i < clave.size(); ++i) {
      clave[i] = 0;
    }
  }
  return clave;
}

}

DestinoDeNodo destino_de(const FichaPublica& publica, bool por_red) {
  if (publica.directo) {
    return DestinoDeNodo{por_red ? red_del_nodo(*publica.directo) : ip_de(*publica.directo), std::string{}};
  }
  if (!publica.relay) {
    return DestinoDeNodo{};
  }
  const auto& camino = publica.relay->camino;
  if (camino.tipo == TipoDeCamino::nombre) {
    std::string nombre = camino.nombre;
    for (char& letra : nombre) {
      if (letra >= 'A' && letra <= 'Z') {
        letra = static_cast<char>(letra + 32);
      }
    }
    return DestinoDeNodo{red::ClaveDeIp{}, nombre};
  }
  return DestinoDeNodo{por_red ? red_del_nodo(camino.direccion) : ip_de(camino.direccion), std::string{}};
}

void vencer_fichas(ListaDeNodo& lista, std::uint64_t fecha) {
  for (auto it = lista.fichas.begin(); it != lista.fichas.end();) {
    const std::uint64_t suya = it->second.ficha.fecha;
    if (fecha > suya && fecha - suya > kSegundosDeVidaDeFicha + kMargenDeRelojDeFicha) {
      lista.cambio[static_cast<std::size_t>(it->first[0] >> 2)] = true;
      it = lista.fichas.erase(it);
    } else {
      ++it;
    }
  }
}

}
