#include "common/protocol/intercambio_nodo.h"

#include <algorithm>
#include <cstdint>

namespace ventrik::protocolo {

void IntercambioDeNodo::cortar(CorteDeNodo motivo) {
  if (corte_ == CorteDeNodo::ninguno) {
    corte_ = motivo;
  }
}

void IntercambioDeNodo::mandar(std::vector<MarcoDeNodo>& salida, TipoMensaje tipo, Escritor escritor) {
  if (cortado()) {
    return;
  }
  if (!escritor.ok()) {
    cortar(CorteDeNodo::mal_hecho);
    salida.clear();
    return;
  }
  auto cuerpo = std::move(escritor).soltar();
  if (cuerpo.size() > topes_.mandados - mandados_) {
    cortar(CorteDeNodo::bytes);
    salida.clear();
    return;
  }
  mandados_ += cuerpo.size();
  salida.push_back(MarcoDeNodo{tipo, std::move(cuerpo)});
}

std::uint16_t IntercambioDeNodo::fichas_comprobadas() const {
  const auto cantidad = std::count_if(lista_->fichas.begin(), lista_->fichas.end(),
                                      [](const auto& entrada) {
                                        return entrada.second.comprobacion == EstadoDeFicha::comprobada;
                                      });
  return cantidad > static_cast<std::size_t>(65535) ? static_cast<std::uint16_t>(65535) : static_cast<std::uint16_t>(cantidad);
}

std::vector<MarcoDeNodo> IntercambioDeNodo::empezar_llamando(std::uint64_t fecha, InstanteDeNodo ahora) {
  std::vector<MarcoDeNodo> salida;
  if (empezado_) {
    cortar(CorteDeNodo::fuera_de_orden);
    return salida;
  }
  empezado_ = true;
  llamando_ = true;
  inicio_ = ahora;
  ultimo_ = ahora;
  NodoHola hola;
  hola.resumenes = resumenes(*lista_, fecha);
  hola.ahora = fecha;
  hola.fichas = fichas_comprobadas();
  Escritor escritor;
  escribir(escritor, hola);
  mandar(salida, TipoMensaje::nodo_hola, std::move(escritor));
  return salida;
}

std::vector<MarcoDeNodo> IntercambioDeNodo::empezar_atendiendo(const NodoHola& hola, std::uint64_t fecha,
                                                               InstanteDeNodo ahora) {
  std::vector<MarcoDeNodo> salida;
  if (empezado_) {
    cortar(CorteDeNodo::fuera_de_orden);
    return salida;
  }
  empezado_ = true;
  llamando_ = false;
  inicio_ = ahora;
  ultimo_ = ahora;
  if (hola.protocolo_minimo > kProtocoloDeNodo || hola.protocolo_maximo < kProtocoloDeNodo) {
    cortar(CorteDeNodo::protocolo);
    return salida;
  }
  if (!reloj_de_nodo_cerca(hola.ahora, fecha)) {
    cortar(CorteDeNodo::reloj);
    return salida;
  }
  mascara_ = cajones_distintos(resumenes(*lista_, fecha), hola.resumenes);
  con_cajones_ = true;
  NodoCajones cajones;
  cajones.ahora = fecha;
  cajones.fichas = fichas_comprobadas();
  cajones.mascara = mascara_;
  Escritor escritor;
  escribir(escritor, cajones);
  mandar(salida, TipoMensaje::nodo_cajones, std::move(escritor));
  if (mascara_ == 0 && !cortado()) {
    yo_listo_ = true;
    otro_listo_ = true;
  }
  return salida;
}

bool IntercambioDeNodo::revisar_plazos(InstanteDeNodo ahora) {
  if (!empezado_ || terminado()) {
    return cortado();
  }
  if (!cortado()) {
    if (ahora - inicio_ >= topes_.total) {
      cortar(CorteDeNodo::tiempo);
    } else if (ahora - ultimo_ >= topes_.quieto) {
      cortar(CorteDeNodo::quieto);
    }
  }
  return cortado();
}

}
