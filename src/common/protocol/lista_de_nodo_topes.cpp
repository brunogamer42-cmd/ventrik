#include "common/protocol/lista_de_nodo.h"
#include <algorithm>

namespace ventrik::protocolo {
namespace {

template <typename Cond>
std::size_t contar(const ListaDeNodo& l,
  const cifrado::Huella::Bytes& h,
  Cond c) {
  return static_cast<std::size_t>(std::count_if(l.fichas.begin(), l.fichas.end(),
    [&](const auto& e){return e.first!=h && e.second.comprobacion!=EstadoDeFicha::fallo && c(e.first,e.second);}));
}
}

Admision topes_de_ficha(const ListaDeNodo& lista,
  const FichaPublica& pub) {
  const auto& huella=pub.huella;
  const std::uint8_t cajon=static_cast<std::uint8_t>(huella[0]>>2);
  if (contar(lista,huella,[](auto&,auto&){return true;})>=lista.topes.fichas) return Admision::lista_llena;
  if (contar(lista,huella,[cajon](const cifrado::Huella::Bytes& k,const FichaDeNodo&){return static_cast<std::uint8_t>(k[0]>>2)==cajon;})>=lista.topes.por_cajon) return Admision::cajon_lleno;
  if (pub.directo) {
    const DestinoDeNodo dst=destino_de(pub,false);
    const DestinoDeNodo dst_red=destino_de(pub,true);
    if (contar(lista,huella,[&dst](auto&,const FichaDeNodo& f){return f.ficha.publica.directo && destino_de(f.ficha.publica,false)==dst;})>=lista.topes.por_ip) return Admision::tope_por_ip;
    if (contar(lista,huella,[&dst_red](auto&,const FichaDeNodo& f){return f.ficha.publica.directo && destino_de(f.ficha.publica,true)==dst_red;})>=lista.topes.por_red) return Admision::tope_por_red;
  }
  if (pub.relay) {
    const auto& hr=pub.relay->huella;
    const DestinoDeNodo cam=destino_de(pub,false);
    if (contar(lista,huella,[&hr](auto&,const FichaDeNodo& f){return f.ficha.publica.relay && f.ficha.publica.relay->huella==hr;})>=lista.topes.por_relay) return Admision::tope_por_relay;
    if (contar(lista,huella,[&cam](auto&,const FichaDeNodo& f){return f.ficha.publica.relay && destino_de(f.ficha.publica,false)==cam;})>=lista.topes.por_relay) return Admision::tope_por_relay;
  }
  return Admision::nueva;
}
}
