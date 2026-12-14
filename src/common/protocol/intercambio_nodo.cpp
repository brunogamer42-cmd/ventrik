#include "common/protocol/intercambio_nodo.h"

#include <algorithm>

namespace ventrik::protocolo {

std::vector<MarcoDeNodo> IntercambioDeNodo::recibir(TipoMensaje tipo, gsl::span<const std::uint8_t> cuerpo,
                                                    std::uint64_t fecha, InstanteDeNodo ahora) {
  if (!empezado_) {
    cortar(CorteDeNodo::fuera_de_orden);
    return {};
  }
  if (cortado() || terminado()) {
    return {};
  }
  if (revisar_plazos(ahora)) {
    return {};
  }
  ultimo_ = ahora;
  if (cuerpo.size() > topes_.recibidos - recibidos_) {
    cortar(CorteDeNodo::bytes);
    return {};
  }
  recibidos_ += cuerpo.size();
  if (cuerpo.size() > kMaximoCuerpoNodo) {
    cortar(CorteDeNodo::mal_hecho);
    return {};
  }
  Lector lector(cuerpo);
  std::vector<MarcoDeNodo> salida;
  switch (tipo) {
    case TipoMensaje::nodo_cajones:
      al_recibir_cajones(lector, fecha, salida);
      break;
    case TipoMensaje::nodo_indice:
      al_recibir_indice(lector, salida);
      break;
    case TipoMensaje::nodo_pedir_fichas:
      al_recibir_pedido(lector, salida);
      break;
    case TipoMensaje::nodo_fichas:
      al_recibir_fichas(lector, fecha, ahora, salida);
      break;
    case TipoMensaje::nodo_listo:
      al_recibir_listo(lector);
      break;
    default:
      cortar(CorteDeNodo::fuera_de_orden);
      break;
  }
  if (cortado()) {
    return {};
  }
  return salida;
}

void IntercambioDeNodo::mandar_indice(std::size_t cajon, std::vector<MarcoDeNodo>& salida) {
  NodoIndice indice;
  indice.cajon = static_cast<std::uint8_t>(cajon);
  for (const auto& entrada : indice_de_cajon(*lista_, cajon)) {
    indice.entradas.push_back(EntradaDeIndiceDeNodo{entrada.huella, entrada.fecha});
    mandadas_.insert(entrada.huella);
  }
  Escritor escritor;
  escribir(escritor, indice);
  mandar(salida, TipoMensaje::nodo_indice, std::move(escritor));
}

void IntercambioDeNodo::seguir(std::vector<MarcoDeNodo>& salida) {
  if (cortado() || !en_vuelo_.empty()) {
    return;
  }
  if (!por_pedir_.empty()) {
    const std::size_t cantidad = std::min(kMaximoFichasPorPedido, por_pedir_.size());
    en_vuelo_.assign(por_pedir_.begin(), por_pedir_.begin() + static_cast<std::ptrdiff_t>(cantidad));
    por_pedir_.erase(por_pedir_.begin(), por_pedir_.begin() + static_cast<std::ptrdiff_t>(cantidad));
    NodoPedirFichas pedido;
    pedido.huellas = en_vuelo_;
    Escritor escritor;
    escribir(escritor, pedido);
    mandar(salida, TipoMensaje::nodo_pedir_fichas, std::move(escritor));
  } else if (!yo_listo_ && indices_recibidos_ == mascara_) {
    yo_listo_ = true;
    Escritor escritor;
    NodoListo listo;
    escribir(escritor, listo);
    mandar(salida, TipoMensaje::nodo_listo, std::move(escritor));
  }
}

void IntercambioDeNodo::al_recibir_cajones(Lector& lector, std::uint64_t fecha, std::vector<MarcoDeNodo>& salida) {
  if (!llamando_ || con_cajones_) {
    cortar(CorteDeNodo::fuera_de_orden);
    return;
  }
  NodoCajones cajones;
  leer(lector, cajones);
  if (!lector.ok()) {
    cortar(CorteDeNodo::mal_hecho);
    return;
  }
  if (cajones.protocolo != kProtocoloDeNodo) {
    cortar(CorteDeNodo::protocolo);
    return;
  }
  if (!reloj_de_nodo_cerca(cajones.ahora, fecha)) {
    cortar(CorteDeNodo::reloj);
    return;
  }
  con_cajones_ = true;
  mascara_ = cajones.mascara;
  if (mascara_ == 0) {
    yo_listo_ = true;
    otro_listo_ = true;
    return;
  }
  for (std::size_t c = 0; c < kCajonesDeNodo; ++c) {
    if ((mascara_ & (std::uint64_t{1} << c)) != 0) {
      mandar_indice(c, salida);
    }
  }
}

}
