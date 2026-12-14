#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "directorio_fichas_de_prueba.h"
#include "common/cifrado/clave.h"
#include "common/protocol/ficha_firmada.h"
#include "common/protocol/lista_de_nodo.h"
#include <doctest/doctest.h>

namespace lista_de_nodo_de_prueba {

constexpr std::uint64_t kFecha = 1800000000;

inline ventrik::protocolo::InstanteDeNodo al_rato(std::chrono::seconds despues = std::chrono::seconds(0)) {
  return ventrik::protocolo::InstanteDeNodo{} + std::chrono::hours(10) + despues;
}

inline const ventrik::cifrado::Clave& clave(std::size_t cual) {
  static std::vector<ventrik::cifrado::Clave> claves;
  while (claves.size() <= cual) {
    auto nueva = ventrik::cifrado::Clave::crear_nueva();
    REQUIRE(nueva.has_value());
    claves.push_back(std::move(*nueva));
  }
  return claves[cual];
}

inline ventrik::protocolo::FichaFirmada firmada(std::size_t cual, const ventrik::protocolo::FichaPublica& publica,
                                                std::uint64_t fecha) {
  const auto ficha = ventrik::protocolo::firmar_ficha(publica, clave(cual), fecha);
  REQUIRE(ficha.has_value());
  return *ficha;
}

inline ventrik::protocolo::FichaFirmada directa(std::size_t cual, const std::string& donde,
                                                std::uint64_t fecha = kFecha) {
  auto publica = directorio_de_prueba::publica_directa();
  publica.directo = directorio_de_prueba::ip(donde.c_str());
  return firmada(cual, publica, fecha);
}

inline ventrik::protocolo::FichaFirmada por_relay(std::size_t cual, std::uint8_t huella_del_relay,
                                                  const std::string& camino, std::uint64_t fecha = kFecha) {
  auto publica = directorio_de_prueba::publica_por_relay();
  publica.relay->huella = directorio_de_prueba::huella_de(huella_del_relay);
  publica.relay->camino = directorio_de_prueba::camino_nombre(camino, 7703);
  return firmada(cual, publica, fecha);
}

inline ventrik::protocolo::Admision admitir(ventrik::protocolo::ListaDeNodo& lista,
                                            const ventrik::protocolo::FichaFirmada& ficha,
                                            const char* quien = "198.51.100.7:7700", std::uint64_t fecha = kFecha,
                                            ventrik::protocolo::InstanteDeNodo ahora = al_rato()) {
  return ventrik::protocolo::admitir_ficha(lista, ficha, directorio_de_prueba::ip(quien), fecha, ahora);
}

inline std::string en(const char* red, int ultimo, int puerto = 7700) {
  return std::string(red) + std::to_string(ultimo) + ":" + std::to_string(puerto);
}

}
