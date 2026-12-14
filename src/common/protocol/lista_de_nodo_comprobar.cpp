#include "common/protocol/lista_de_nodo.h"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace ventrik::protocolo {
namespace {

bool toca_limpiar(InstanteDeNodo instante, InstanteDeNodo ahora, std::chrono::seconds espera) {
  return ahora - instante >= espera;
}

std::size_t contar_fallos(const ListaDeNodo& lista) {
  return static_cast<std::size_t>(std::count_if(
      lista.fichas.begin(), lista.fichas.end(),
      [](const std::pair<const cifrado::Huella::Bytes, FichaDeNodo>& entrada) {
        return entrada.second.comprobacion == EstadoDeFicha::fallo;
      }));
}

}

std::size_t comprobar_fichas(ListaDeNodo& lista, const ComprobadorDeNodo& comprobador, InstanteDeNodo ahora) {
  if (!comprobador) return 0;
  const std::chrono::seconds espera = lista.topes.espera_de_comprobacion;
  for (auto it = lista.comprobado_por_ip.begin(); it != lista.comprobado_por_ip.end();) {
    if (toca_limpiar(it->second, ahora, espera)) {
      it = lista.comprobado_por_ip.erase(it);
    } else {
      ++it;
    }
  }
  for (auto it = lista.comprobado_por_red.begin(); it != lista.comprobado_por_red.end();) {
    std::vector<InstanteDeNodo>& instantes = it->second;
    instantes.erase(std::remove_if(instantes.begin(), instantes.end(),
                                   [ahora, espera](InstanteDeNodo instante) {
                                     return toca_limpiar(instante, ahora, espera);
                                   }),
                    instantes.end());
    if (instantes.empty()) {
      it = lista.comprobado_por_red.erase(it);
    } else {
      ++it;
    }
  }
  while (!lista.comprobaciones.empty() && ahora - lista.comprobaciones.front() >= std::chrono::seconds(60)) {
    lista.comprobaciones.pop_front();
  }
  std::size_t comprobadas = 0;
  for (auto& entrada : lista.fichas) {
    if (lista.comprobaciones.size() >= lista.topes.comprobaciones_por_minuto) break;
    FichaDeNodo& guardada = entrada.second;
    if (guardada.comprobacion != EstadoDeFicha::sin_comprobar) continue;
    const DestinoDeNodo ip = destino_de(guardada.ficha.publica, false);
    const DestinoDeNodo red = destino_de(guardada.ficha.publica, true);
    if (lista.comprobado_por_ip.find(ip) != lista.comprobado_por_ip.end()) continue;
    const auto en_red = lista.comprobado_por_red.find(red);
    if (en_red != lista.comprobado_por_red.end() && en_red->second.size() >= lista.topes.comprobaciones_por_red) {
      continue;
    }
    lista.comprobado_por_ip[ip] = ahora;
    lista.comprobado_por_red[red].push_back(ahora);
    lista.comprobaciones.push_back(ahora);
    guardada.comprobacion = comprobador(guardada.ficha) ? EstadoDeFicha::comprobada : EstadoDeFicha::fallo;
    guardada.comprobada_en = ahora;
    lista.cambio[static_cast<std::size_t>(guardada.ficha.publica.huella[0] >> 2)] = true;
    ++comprobadas;
  }
  while (contar_fallos(lista) > lista.topes.fallos_recordados) {
    auto peor = lista.fichas.end();
    for (auto it = lista.fichas.begin(); it != lista.fichas.end(); ++it) {
      if (it->second.comprobacion != EstadoDeFicha::fallo) continue;
      if (peor == lista.fichas.end() || it->second.comprobada_en < peor->second.comprobada_en) peor = it;
    }
    if (peor == lista.fichas.end()) break;
    lista.fichas.erase(peor);
  }
  return comprobadas;
}

}
