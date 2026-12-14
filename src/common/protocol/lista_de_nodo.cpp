#include "common/protocol/lista_de_nodo.h"
#include "common/protocol/libreta_nodos.h"

#include <algorithm>

namespace ventrik::protocolo {
namespace {

bool misma_direccion(const FichaPublica& a, const FichaPublica& b) {
  if (a.directo.has_value() != b.directo.has_value()) {
    return false;
  }
  if (a.directo.has_value() && !red::operator==(*a.directo, *b.directo)) {
    return false;
  }
  if (a.relay.has_value() != b.relay.has_value()) {
    return false;
  }
  if (!a.relay.has_value()) {
    return true;
  }
  return a.relay->huella == b.relay->huella &&
         a.relay->camino.tipo == b.relay->camino.tipo &&
         red::operator==(a.relay->camino.direccion, b.relay->camino.direccion) &&
         a.relay->camino.nombre == b.relay->camino.nombre;
}

}

Admision admitir_ficha(ListaDeNodo& lista, const FichaFirmada& ficha, const red::Direccion& quien_la_paso,
                       std::uint64_t fecha, InstanteDeNodo ahora) {
  const auto huella = ficha.publica.huella;
  const std::size_t cajon = static_cast<std::size_t>(huella[0] >> 2);
  const auto existente = lista.fichas.find(huella);
  const bool habia_existente = existente != lista.fichas.end();

  if (habia_existente && existente->second.ficha.fecha >= ficha.fecha) {
    return Admision::igual_o_vieja;
  }

  const Admision tope = topes_de_ficha(lista, ficha.publica);
  if (tope != Admision::nueva) {
    return tope;
  }

  const bool sigue = habia_existente &&
                     existente->second.comprobacion == EstadoDeFicha::comprobada &&
                     misma_direccion(existente->second.ficha.publica, ficha.publica) &&
                     ahora - existente->second.comprobada_en < lista.topes.espera_de_comprobacion;

  const red::ClaveDeIp de = red_del_nodo(quien_la_paso);
  if (!sigue) {
    const std::size_t pendientes = static_cast<std::size_t>(std::count_if(
      lista.fichas.begin(), lista.fichas.end(),
      [&huella, &de](const auto& elemento) {
        return elemento.first != huella &&
               elemento.second.comprobacion == EstadoDeFicha::sin_comprobar &&
               elemento.second.red_de_quien_la_paso == de;
      }));
    if (pendientes >= lista.topes.pendientes_por_red) {
      return Admision::tope_de_pendientes;
    }
  }

  if (!es_ficha_firmada_valida(ficha, fecha)) {
    return Admision::invalida;
  }

  const InstanteDeNodo comprobada_en = sigue ? existente->second.comprobada_en : InstanteDeNodo{};
  lista.fichas[huella] = FichaDeNodo{
    ficha,
    sigue ? EstadoDeFicha::comprobada : EstadoDeFicha::sin_comprobar,
    de,
    comprobada_en};
  lista.cambio[cajon] = true;
  return habia_existente ? Admision::renovada : Admision::nueva;
}

}
