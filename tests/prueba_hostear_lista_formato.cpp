#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/secreto.h"
#include "common/niveles.h"
#include "common/protocol/directorio_config.h"
#include "common/protocol/hostear.h"
#include "caminos_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;

namespace {
using Bytes = std::vector<std::uint8_t>;

ServidorNuevo nuevo_con_lista(const char* pais) {
  ServidorNuevo nuevo;
  nuevo.nombre = "Casa";
  ventrik::elegir_nivel(nuevo.seguridad, ventrik::Nivel::basico);
  nuevo.dueno.fill(7);
  nuevo.dueno[0] = 0x04;
  nuevo.nombre_dueno = "Ana";
  nuevo.lista.aparecer = true;
  nuevo.lista.descripcion = "Charla de amigos";
  nuevo.lista.etiquetas = {"voz", "amigos"};
  nuevo.lista.pais = pais;
  nuevo.lista.ciudad = "Rosario";
  nuevo.lista.reglas = "Se amable";
  nuevo.lista.directorios = {caminos_de_prueba::relay_de_prueba()};
  nuevo.red.relays = {caminos_de_prueba::relay_de_prueba()};
  return nuevo;
}

Bytes en_bytes(const ServidorNuevo& nuevo) {
  const auto armado = armar_servidor_nuevo(nuevo);
  return Bytes(armado.bytes().begin(), armado.bytes().end());
}
}

TEST_CASE("ServidorNuevoLlevaLaListaPublica") {
  const auto nuevo = nuevo_con_lista("AR");
  REQUIRE(es_config_de_lista_valida(nuevo.lista));
  const Bytes bytes = en_bytes(nuevo);
  REQUIRE_FALSE(bytes.empty());
  CHECK(bytes[0] == 4);
  Bytes lista_y_red = caminos_de_prueba::escrito(escribir_config_de_lista, nuevo.lista);
  const Bytes red = caminos_de_prueba::escrito(escribir_config_de_red, nuevo.red);
  lista_y_red.insert(lista_y_red.end(), red.begin(), red.end());
  CHECK(std::search(bytes.begin(), bytes.end(), lista_y_red.begin(), lista_y_red.end()) != bytes.end());
  const auto leido = leer_servidor_nuevo(bytes);
  REQUIRE(leido);
  CHECK(leido->lista.aparecer);
  CHECK(leido->lista.descripcion == "Charla de amigos");
  CHECK(leido->lista.etiquetas == std::vector<std::string>{"voz", "amigos"});
  CHECK(leido->lista.pais == "AR");
  CHECK(leido->lista.ciudad == "Rosario");
  CHECK(leido->lista.reglas == "Se amable");
  REQUIRE(leido->lista.directorios.size() == 1);
  CHECK(leido->lista.directorios[0].huella == caminos_de_prueba::relay_de_prueba().huella);
  CHECK(leido->red.relays.size() == 1);
  const auto de_fabrica = leer_servidor_nuevo(en_bytes([] {
    auto sin_lista = nuevo_con_lista("AR");
    sin_lista.lista = ConfigDeLista{};
    return sin_lista;
  }()));
  REQUIRE(de_fabrica);
  CHECK_FALSE(de_fabrica->lista.aparecer);
  CHECK(de_fabrica->lista.directorios.empty());
}

TEST_CASE("ServidorNuevoConListaInvalidaNoPasa") {
  const auto invalida = nuevo_con_lista("ar");
  REQUIRE_FALSE(es_config_de_lista_valida(invalida.lista));
  CHECK(armar_servidor_nuevo(invalida).size() == 0);
  auto con_muchos = nuevo_con_lista("AR");
  con_muchos.lista.directorios.assign(kMaximoDirectoriosAgregados + 1, caminos_de_prueba::relay_de_prueba());
  CHECK(armar_servidor_nuevo(con_muchos).size() == 0);
}

TEST_CASE("LeerServidorNuevoConListaInvalidaNoPasa") {
  const auto buena = nuevo_con_lista("AR");
  const Bytes bytes = en_bytes(buena);
  REQUIRE_FALSE(bytes.empty());
  const Bytes lista_buena = caminos_de_prueba::escrito(escribir_config_de_lista, buena.lista);
  Bytes lista_mala = lista_buena;
  const Bytes pais{0x41, 0x52};
  const auto en_pais = std::search(lista_mala.begin(), lista_mala.end(), pais.begin(), pais.end());
  REQUIRE(en_pais != lista_mala.end());
  *en_pais = 0x61;
  *(en_pais + 1) = 0x72;
  const auto lugar = std::search(bytes.begin(), bytes.end(), lista_buena.begin(), lista_buena.end());
  REQUIRE(lugar != bytes.end());
  Bytes rota = bytes;
  std::copy(lista_mala.begin(), lista_mala.end(), rota.begin() + (lugar - bytes.begin()));
  CHECK(leer_servidor_nuevo(bytes).has_value());
  CHECK_FALSE(leer_servidor_nuevo(rota).has_value());
}

TEST_CASE("ServidorNuevoV3NoSeLee") {
  Bytes bytes = en_bytes(nuevo_con_lista("AR"));
  REQUIRE_FALSE(bytes.empty());
  REQUIRE(bytes[0] == 4);
  bytes[0] = 3;
  CHECK_FALSE(leer_servidor_nuevo(bytes).has_value());
  bytes[0] = 5;
  CHECK_FALSE(leer_servidor_nuevo(bytes).has_value());
}
