#pragma once

#include <string>

#include "caminos_de_prueba.h"
#include "directorio_de_prueba.h"
#include "common/protocol/directorio_fichas.h"

namespace directorio_de_prueba {

using caminos_de_prueba::camino_ip;
using caminos_de_prueba::camino_nombre;
using caminos_de_prueba::escrito;
using caminos_de_prueba::falla_al_escribir;
using caminos_de_prueba::huella_de;
using caminos_de_prueba::ip;
using caminos_de_prueba::leido;

inline std::string nombre_de_host_maximo() {
  return std::string(63, 'a') + "." + std::string(63, 'b') + "." + std::string(63, 'c') + "." + std::string(61, 'd');
}

inline ventrik::protocolo::RelayDeFicha relay_de_ficha_por_nombre() {
  ventrik::protocolo::RelayDeFicha relay;
  relay.camino = camino_nombre("relay.ventrik.example", 7703);
  relay.huella = huella_de(100);
  return relay;
}

inline ventrik::protocolo::RelayDeFicha relay_de_ficha_por_ip(const char* direccion) {
  ventrik::protocolo::RelayDeFicha relay;
  relay.camino = camino_ip(direccion);
  relay.huella = huella_de(100);
  return relay;
}

inline ventrik::protocolo::FichaAnotada anotada_directa() {
  ventrik::protocolo::FichaAnotada anotada;
  anotada.ficha = ficha_comun();
  anotada.puerto = 7700;
  return anotada;
}

inline ventrik::protocolo::FichaAnotada anotada_por_relay() {
  ventrik::protocolo::FichaAnotada anotada;
  anotada.ficha = ficha_comun();
  anotada.relay = relay_de_ficha_por_nombre();
  anotada.ms_al_relay = 42;
  return anotada;
}

inline ventrik::protocolo::FichaAnotada anotada_maxima() {
  ventrik::protocolo::FichaAnotada anotada;
  anotada.ficha = ficha_maxima();
  ventrik::protocolo::RelayDeFicha relay;
  relay.camino = camino_nombre(nombre_de_host_maximo(), 65535);
  relay.huella = huella_de(9);
  anotada.relay = relay;
  anotada.ms_al_relay = 5000;
  return anotada;
}

inline ventrik::protocolo::FichaPublica publica_directa() {
  ventrik::protocolo::FichaPublica publica;
  publica.huella = huella_de(1);
  publica.version_de_protocolo = 12;
  publica.ficha = ficha_comun();
  publica.directo = ip("203.0.113.10:7700");
  return publica;
}

inline ventrik::protocolo::FichaPublica publica_por_relay() {
  ventrik::protocolo::FichaPublica publica;
  publica.huella = huella_de(2);
  publica.version_de_protocolo = 12;
  publica.ficha = ficha_comun();
  publica.relay = relay_de_ficha_por_nombre();
  publica.ms_al_relay = 42;
  return publica;
}

inline ventrik::protocolo::FichaPublica publica_maxima() {
  ventrik::protocolo::FichaPublica publica;
  publica.huella = huella_de(3);
  publica.version_de_protocolo = 65535;
  publica.ficha = ficha_maxima();
  ventrik::protocolo::RelayDeFicha relay;
  relay.camino = camino_nombre(nombre_de_host_maximo(), 65535);
  relay.huella = huella_de(9);
  publica.relay = relay;
  publica.ms_al_relay = 5000;
  return publica;
}

}
