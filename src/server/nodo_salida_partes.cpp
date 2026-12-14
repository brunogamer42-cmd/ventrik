#include "server/nodo_del_servidor.h"
#include <vector>
namespace ventrik::servidor {
void NodoDelServidor::atender(bool es_nodo, std::uint64_t fecha, Instante ahora) {
  if (!es_nodo) {
    vaciar();
    return;
  }
  protocolo::vencer_fichas(lista_, fecha);
  if (opciones_.comprobador) {
    protocolo::comprobar_fichas(lista_, opciones_.comprobador, ahora);
  }
  if (!destino_) {
    if (ahora < proxima_salida_) {
      return;
    }
    proxima_salida_ = ahora + opciones_.cada;
    destino_ = siguiente_de_la_rueda(opciones_.puertas, libreta_, rueda_);
    if (!destino_) {
      return;
    }
    contesto_ = false;
    salida_desde_ = ahora;
    conectando_ = red::empezar_a_conectar(destino_->direccion);
    if (!conectando_.valido()) {
      terminar_salida(fecha);
      return;
    }
  }
  seguir_salida(fecha, ahora);
}
const red::Socket* NodoDelServidor::socket_de_salida() const {
  if (consulta_) {
    return &consulta_->socket();
  }
  if (destino_ && conectando_.valido()) {
    return &conectando_;
  }
  return nullptr;
}
bool NodoDelServidor::salida_quiere_escribir() const {
  if (consulta_) {
    return consulta_->quiere_escribir() || !consulta_->por_enviar().empty();
  }
  return destino_.has_value() && conectando_.valido();
}
bool NodoDelServidor::mandar_salida(const std::vector<protocolo::MarcoDeNodo>& marcos, Instante ahora) {
  std::vector<std::uint8_t> bytes;
  if (!armar(marcos, ahora, bytes)) {
    return false;
  }
  if (!bytes.empty()) {
    consulta_->mandar_armado(bytes);
  }
  return !consulta_->cortada();
}
void NodoDelServidor::terminar_salida(std::uint64_t fecha) {
  if (destino_) {
    bool contesto = contesto_;
    if (saliente_ && saliente_->cortado()) {
      const protocolo::CorteDeNodo corte = saliente_->corte();
      if (corte == protocolo::CorteDeNodo::protocolo ||
          corte == protocolo::CorteDeNodo::reloj ||
          corte == protocolo::CorteDeNodo::mal_hecho ||
          corte == protocolo::CorteDeNodo::fuera_de_orden ||
          corte == protocolo::CorteDeNodo::no_pedido) {
        contesto = false;
      }
    }
    al_terminar_salida(libreta_, *destino_, contesto, fecha);
  }
  saliente_.reset();
  consulta_.reset();
  conectando_ = red::Socket{};
  destino_.reset();
  contesto_ = false;
}
void NodoDelServidor::vaciar() {
  entrantes_.clear();
  saliente_.reset();
  consulta_.reset();
  conectando_ = red::Socket{};
  destino_.reset();
  contesto_ = false;
  if (!lista_.fichas.empty()) {
    lista_ = protocolo::ListaDeNodo{};
  }
}
}
