#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "common/protocol/directorio_ficha.h"
#include <doctest/doctest.h>

namespace directorio_de_prueba {

using Bytes = std::vector<std::uint8_t>;

inline std::string repetir(const std::string& pieza, std::size_t veces) {
  std::string texto;
  for (std::size_t i = 0; i < veces; ++i) {
    texto += pieza;
  }
  return texto;
}

inline ventrik::protocolo::Ficha ficha_comun() {
  using namespace ventrik::protocolo;
  Ficha ficha;
  ficha.nombre = "Escuadron Alfa";
  ficha.descripcion = "Charla y partidas por la noche";
  ficha.categoria = Categoria::shooters;
  ficha.etiquetas = {"fps", "latam"};
  ficha.pais = "AR";
  ficha.ciudad = "Rosario";
  ficha.personas = 7;
  ficha.tope = 20;
  ficha.con_contrasena = true;
  ficha.nivel = ventrik::Nivel::reforzado;
  ficha.canales = {{"General", 4}, {"Musica", 3}};
  ficha.reglas = "Respeto primero.\nSin spam.";
  return ficha;
}

inline ventrik::protocolo::Ficha ficha_maxima() {
  using namespace ventrik::protocolo;
  const std::string ene = "\xC3\xB1";
  const std::string euro = "\xE2\x82\xAC";
  Ficha ficha;
  ficha.nombre = repetir(ene, 32);
  ficha.descripcion = repetir(euro, 140);
  ficha.categoria = Categoria::musica;
  const std::string marca = "\xE2\x84\xA2";
  ficha.etiquetas = {repetir(euro, 16), repetir(euro, 15) + marca, repetir(euro, 14) + repetir(marca, 2)};
  ficha.pais = "ZZ";
  ficha.ciudad = repetir(ene, 32);
  ficha.personas = 65535;
  ficha.tope = 65535;
  ficha.con_contrasena = true;
  ficha.solo_con_invitacion = true;
  ficha.nivel = ventrik::Nivel::personalizado;
  for (std::size_t i = 0; i < kMaximoCanalesEnFicha; ++i) {
    ficha.canales.push_back({repetir(ene, 32), 65535});
  }
  ficha.reglas = repetir(euro, 300);
  return ficha;
}

inline void comparar(const ventrik::protocolo::Ficha& a, const ventrik::protocolo::Ficha& b) {
  CHECK(a.nombre == b.nombre);
  CHECK(a.descripcion == b.descripcion);
  CHECK(a.categoria == b.categoria);
  CHECK(a.etiquetas == b.etiquetas);
  CHECK(a.pais == b.pais);
  CHECK(a.ciudad == b.ciudad);
  CHECK(a.personas == b.personas);
  CHECK(a.tope == b.tope);
  CHECK(a.con_contrasena == b.con_contrasena);
  CHECK(a.solo_con_invitacion == b.solo_con_invitacion);
  CHECK(a.nivel == b.nivel);
  REQUIRE(a.canales.size() == b.canales.size());
  for (std::size_t i = 0; i < a.canales.size(); ++i) {
    CHECK(a.canales[i].nombre == b.canales[i].nombre);
    CHECK(a.canales[i].personas == b.canales[i].personas);
  }
  CHECK(a.reglas == b.reglas);
}

}
