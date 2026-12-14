#include "server/nodo_del_servidor.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/pedidos.h"
#include <algorithm>
#include <utility>

namespace ventrik::servidor {

HolaDeNodo NodoDelServidor::atender_hola(std::uint32_t id, const red::Direccion& origen,
                                         gsl::span<const std::uint8_t> cuerpo, bool es_nodo,
                                         std::uint64_t fecha, Instante ahora, std::vector<std::uint8_t>& salida) {
  protocolo::NodoHola hola;
  protocolo::Lector lector(cuerpo);
  protocolo::leer(lector, hola);
  if (!lector.terminado()) {
    return HolaDeNodo::falla;
  }
  if (entrantes_.count(id) != 0) {
    return HolaDeNodo::falla;
  }
  const auto negar = [&salida] {
    if (!protocolo::armar_mensaje(
            protocolo::DirectorioNegado{protocolo::TipoMensaje::nodo_hola, protocolo::MotivoDirectorio::no_permitido, 0},
            salida)) {
      salida.clear();
    }
    return HolaDeNodo::negar;
  };
  if (!es_nodo) {
    return negar();
  }
  const auto ip = ip_de_tope(origen);
  if (entrantes_.size() >= opciones_.a_la_vez) {
    return negar();
  }
  const auto cantidad = std::count_if(entrantes_.begin(), entrantes_.end(),
                                      [ip](const auto& p) { return p.second.ip == ip; });
  if (static_cast<std::size_t>(cantidad) >= opciones_.a_la_vez_por_ip) {
    return negar();
  }
  if (!tope_.tomar(origen, ahora)) {
    return negar();
  }
  auto intercambio = std::make_unique<protocolo::IntercambioDeNodo>(lista_, origen, opciones_.intercambio);
  const auto marcos = intercambio->empezar_atendiendo(hola, fecha, ahora);
  if (intercambio->cortado()) {
    return HolaDeNodo::cerrar;
  }
  if (!armar(marcos, ahora, salida)) {
    salida.clear();
    return HolaDeNodo::cerrar;
  }
  if (intercambio->terminado()) {
    return HolaDeNodo::cerrar;
  }
  entrantes_.emplace(id, Entrante{std::move(intercambio), ip});
  return HolaDeNodo::atendido;
}

PasoDeNodo NodoDelServidor::recibir(std::uint32_t id, std::uint16_t tipo, gsl::span<const std::uint8_t> cuerpo,
                                    std::uint64_t fecha, Instante ahora, std::vector<std::uint8_t>& salida) {
  auto it = entrantes_.find(id);
  if (it == entrantes_.end()) {
    return PasoDeNodo::cortar;
  }
  const auto marcos = it->second.intercambio->recibir(static_cast<protocolo::TipoMensaje>(tipo), cuerpo, fecha, ahora);
  if (it->second.intercambio->cortado()) {
    const auto corte = it->second.intercambio->corte();
    entrantes_.erase(it);
    if (corte == protocolo::CorteDeNodo::mal_hecho || corte == protocolo::CorteDeNodo::fuera_de_orden ||
        corte == protocolo::CorteDeNodo::no_pedido) {
      return PasoDeNodo::falla;
    }
    return PasoDeNodo::cortar;
  }
  if (!armar(marcos, ahora, salida)) {
    entrantes_.erase(it);
    return PasoDeNodo::cortar;
  }
  if (it->second.intercambio->terminado()) {
    entrantes_.erase(it);
    return PasoDeNodo::listo;
  }
  return PasoDeNodo::sigue;
}

bool NodoDelServidor::sigue(std::uint32_t id, Instante ahora) {
  auto it = entrantes_.find(id);
  if (it == entrantes_.end()) {
    return false;
  }
  if (it->second.intercambio->revisar_plazos(ahora)) {
    entrantes_.erase(it);
    return false;
  }
  return true;
}

void NodoDelServidor::soltar(std::uint32_t id) {
  entrantes_.erase(id);
}

}
