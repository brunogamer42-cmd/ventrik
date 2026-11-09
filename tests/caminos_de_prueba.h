#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "common/protocol/caminos.h"
#include "common/red/red.h"
#include <doctest/doctest.h>

namespace caminos_de_prueba {

using Bytes = std::vector<std::uint8_t>;

inline ventrik::red::Direccion ip(const char* texto) {
  const auto leida = ventrik::red::leer_direccion(texto);
  REQUIRE(leida);
  return *leida;
}

inline ventrik::protocolo::Camino camino_ip(const char* texto) {
  ventrik::protocolo::Camino camino;
  camino.direccion = ip(texto);
  camino.tipo = camino.direccion.familia == ventrik::red::Familia::ipv6 ? ventrik::protocolo::TipoDeCamino::ipv6
                                                                         : ventrik::protocolo::TipoDeCamino::ipv4;
  return camino;
}

inline ventrik::protocolo::Camino camino_nombre(const std::string& nombre, std::uint16_t puerto) {
  ventrik::protocolo::Camino camino;
  camino.tipo = ventrik::protocolo::TipoDeCamino::nombre;
  camino.nombre = nombre;
  camino.direccion.puerto = puerto;
  return camino;
}

inline ventrik::cifrado::Huella::Bytes huella_de(std::uint8_t semilla) {
  ventrik::cifrado::Huella::Bytes huella{};
  for (std::size_t i = 0; i < huella.size(); ++i) {
    huella[i] = static_cast<std::uint8_t>(semilla + i);
  }
  return huella;
}

inline ventrik::protocolo::RelayConocido relay_de_prueba() {
  ventrik::protocolo::RelayConocido relay;
  relay.nombre = "Relay de Bruno";
  relay.camino = camino_nombre("relay.ventrik.example", 7703);
  relay.huella = huella_de(100);
  return relay;
}

template <typename T>
Bytes escrito(void (*escribir)(ventrik::protocolo::Escritor&, const T&), const T& valor) {
  ventrik::protocolo::Escritor escritor;
  escribir(escritor, valor);
  REQUIRE(escritor.ok());
  return escritor.datos();
}

template <typename T>
bool falla_al_escribir(void (*escribir)(ventrik::protocolo::Escritor&, const T&), const T& valor) {
  ventrik::protocolo::Escritor escritor;
  escribir(escritor, valor);
  return !escritor.ok();
}

template <typename T>
std::optional<T> leido(void (*leer)(ventrik::protocolo::Lector&, T&), const Bytes& bytes) {
  ventrik::protocolo::Lector lector(bytes);
  T valor{};
  leer(lector, valor);
  if (!lector.terminado()) {
    return std::nullopt;
  }
  return valor;
}

}
