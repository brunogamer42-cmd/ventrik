#pragma once

#include <optional>

#include "directorio_de_prueba.h"
#include "common/protocol/bytes.h"
#include "common/protocol/pedidos.h"
#include <doctest/doctest.h>

namespace directorio_de_prueba {

template <typename T>
Bytes cuerpo_de(const T& mensaje) {
  ventrik::protocolo::Escritor escritor;
  escribir(escritor, mensaje);
  REQUIRE(escritor.ok());
  return escritor.datos();
}

template <typename T>
bool no_se_escribe_mensaje(const T& mensaje) {
  ventrik::protocolo::Escritor escritor;
  escribir(escritor, mensaje);
  return !escritor.ok();
}

template <typename T>
std::optional<T> leido_como(const Bytes& bytes) {
  return ventrik::protocolo::leer_mensaje<T>(bytes);
}

}
