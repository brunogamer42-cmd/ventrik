#include "relay/servidores.h"
#include "relay/filtros.h"

#include <algorithm>
#include <iterator>

namespace ventrik::relay {

void TablaDeServidores::quitar(std::uint32_t id) {
  servidores_.erase(std::remove_if(servidores_.begin(), servidores_.end(),
                                   [id](const auto& servidor) { return servidor->id == id; }),
                    servidores_.end());
}

ServidorAnotado* TablaDeServidores::por_huella(const cifrado::Huella::Bytes& huella) {
  for (const auto& servidor : servidores_) {
    if (servidor->huella == huella) return servidor.get();
  }
  return nullptr;
}

ServidorAnotado* TablaDeServidores::por_id(std::uint32_t id) {
  for (const auto& servidor : servidores_) {
    if (servidor->id == id) return servidor.get();
  }
  return nullptr;
}

ServidorAnotado* TablaDeServidores::por_consulta(std::uint32_t consulta) {
  for (const auto& servidor : servidores_) {
    if (servidor->consulta == consulta) return servidor.get();
  }
  return nullptr;
}

void TablaDeServidores::contar_admitidas(std::uint32_t id, std::uint16_t admitidas, Instante ahora) {
  ServidorAnotado* servidor = por_id(id);
  if (servidor == nullptr) return;
  if (admitidas > 0 || servidor->admitidas > 0) servidor->ultima_gente = ahora;
  servidor->admitidas = admitidas;
}

void TablaDeServidores::bloquear(std::uint32_t id, const red::Direccion& ip, std::chrono::seconds tiempo,
                                 Instante ahora) {
  ServidorAnotado* servidor = por_id(id);
  if (servidor == nullptr) return;
  tiempo = std::min(tiempo, kBloqueoMaximo);
  if (tiempo.count() <= 0) return;
  for (auto posicion = servidor->bloqueadas.begin(); posicion != servidor->bloqueadas.end();) {
    if (posicion->second <= ahora) posicion = servidor->bloqueadas.erase(posicion); else ++posicion;
  }
  const red::ClaveDeIp clave = bloque_de(ip, 64);
  if (servidor->bloqueadas.find(clave) == servidor->bloqueadas.end() && servidor->bloqueadas.size() >= kMaximoBloqueadas) {
    const auto menor = std::min_element(servidor->bloqueadas.begin(), servidor->bloqueadas.end(),
                                        [](const auto& uno, const auto& otro) { return uno.second < otro.second; });
    if (menor != servidor->bloqueadas.end()) servidor->bloqueadas.erase(menor);
  }
  servidor->bloqueadas[clave] = ahora + tiempo;
}

bool TablaDeServidores::bloqueada(std::uint32_t id, const red::Direccion& ip, Instante ahora) const {
  const ServidorAnotado* encontrado = nullptr;
  for (const auto& servidor : servidores_) {
    if (servidor->id == id) { encontrado = servidor.get(); break; }
  }
  if (encontrado == nullptr) return false;
  const auto posicion = encontrado->bloqueadas.find(bloque_de(ip, 64));
  if (posicion == encontrado->bloqueadas.end()) return false;
  return ahora < posicion->second;
}

bool TablaDeServidores::sumar_cuota(ServidorAnotado& servidor, std::uint64_t bytes, Instante ahora) {
  const bool propia = servidor.cuota.sumar(bytes, ahora);
  bool de_ip = true;
  const auto posicion = cuota_por_ip_.find(ventrik::servidor::clave_de_tope(servidor.ip));
  if (posicion != cuota_por_ip_.end()) de_ip = posicion->second.sumar(bytes, ahora);
  return propia && de_ip;
}

}
