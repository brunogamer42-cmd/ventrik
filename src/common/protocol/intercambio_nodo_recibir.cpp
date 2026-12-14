#include "common/protocol/intercambio_nodo.h"

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

namespace ventrik::protocolo {

void IntercambioDeNodo::al_recibir_indice(Lector& lector, std::vector<MarcoDeNodo>& salida) {
  if (!con_cajones_) { cortar(CorteDeNodo::fuera_de_orden); return; }
  NodoIndice indice;
  leer(lector, indice);
  if (!lector.ok()) { cortar(CorteDeNodo::mal_hecho); return; }
  const auto bit = std::uint64_t{1} << indice.cajon;
  if ((mascara_ & bit) == 0 || (indices_recibidos_ & bit) != 0) { cortar(CorteDeNodo::no_pedido); return; }
  indices_recibidos_ |= bit;
  if (!llamando_) { mandar_indice(indice.cajon, salida); }
  std::vector<HuellaYFecha> local;
  local.reserve(indice.entradas.size());
  for (const auto& entrada : indice.entradas) { local.push_back({entrada.huella, entrada.fecha}); }
  const auto faltan = que_me_falta(*lista_, local);
  por_pedir_.insert(por_pedir_.end(), faltan.begin(), faltan.end());
  seguir(salida);
}

void IntercambioDeNodo::al_recibir_pedido(Lector& lector, std::vector<MarcoDeNodo>& salida) {
  if (!con_cajones_ || otro_listo_) { cortar(CorteDeNodo::fuera_de_orden); return; }
  NodoPedirFichas pedido;
  leer(lector, pedido);
  if (!lector.ok()) { cortar(CorteDeNodo::mal_hecho); return; }
  for (const auto& huella : pedido.huellas) {
    if (mandadas_.erase(huella) == 0) { cortar(CorteDeNodo::no_pedido); return; }
  }
  NodoFichas fichas;
  fichas.fichas = fichas_pedidas(*lista_, pedido.huellas);
  Escritor escritor;
  escribir(escritor, fichas);
  mandar(salida, TipoMensaje::nodo_fichas, std::move(escritor));
}

void IntercambioDeNodo::al_recibir_fichas(Lector& lector, std::uint64_t fecha, InstanteDeNodo ahora,
                                          std::vector<MarcoDeNodo>& salida) {
  if (en_vuelo_.empty()) { cortar(CorteDeNodo::no_pedido); return; }
  NodoFichas fichas;
  leer(lector, fichas);
  if (!lector.ok()) { cortar(CorteDeNodo::mal_hecho); return; }
  for (const auto& ficha : fichas.fichas) {
    auto it = std::find(en_vuelo_.begin(), en_vuelo_.end(), ficha.publica.huella);
    if (it == en_vuelo_.end()) { cortar(CorteDeNodo::no_pedido); return; }
    en_vuelo_.erase(it);
  }
  for (const auto& ficha : fichas.fichas) { admitir_ficha(*lista_, ficha, quien_, fecha, ahora); }
  en_vuelo_.clear();
  seguir(salida);
}

void IntercambioDeNodo::al_recibir_listo(Lector& lector) {
  if (!con_cajones_ || otro_listo_) { cortar(CorteDeNodo::fuera_de_orden); return; }
  NodoListo listo;
  leer(lector, listo);
  if (!lector.ok()) { cortar(CorteDeNodo::mal_hecho); return; }
  otro_listo_ = true;
}

}
