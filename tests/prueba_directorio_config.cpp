#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "directorio_de_prueba.h"
#include "caminos_de_prueba.h"
#include "common/protocol/bytes.h"
#include "common/protocol/directorio_config.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;
using caminos_de_prueba::camino_ip;
using caminos_de_prueba::camino_nombre;
using caminos_de_prueba::huella_de;

namespace {

using Bytes = std::vector<std::uint8_t>;

RelayConocido directorio_numero(std::uint8_t numero) {
  RelayConocido relay;
  relay.nombre = "Directorio " + std::to_string(numero);
  relay.camino = camino_nombre("directorio" + std::to_string(numero) + ".example.org", 7702);
  relay.huella = huella_de(numero);
  return relay;
}

ConfigDeLista config_comun() {
  ConfigDeLista config;
  config.aparecer = true;
  config.oficial = false;
  config.oficial_local = true;
  config.directorios = {directorio_numero(1), directorio_numero(2)};
  config.directorios[1].camino = camino_ip("203.0.113.10:7702");
  config.descripcion = "Charla y partidas por la noche";
  config.categoria = Categoria::shooters;
  config.etiquetas = {"fps", "latam"};
  config.pais = "AR";
  config.ciudad = "Rosario";
  config.reglas = "Respeto primero.\nSin spam.";
  return config;
}

Bytes escrita(const ConfigDeLista& config) {
  Escritor escritor;
  escribir_config_de_lista(escritor, config);
  REQUIRE(escritor.ok());
  return escritor.datos();
}

bool no_se_escribe(const ConfigDeLista& config) {
  Escritor escritor;
  escribir_config_de_lista(escritor, config);
  return !escritor.ok();
}

std::optional<ConfigDeLista> leida(const Bytes& bytes) {
  Lector lector(bytes);
  ConfigDeLista config;
  leer_config_de_lista(lector, config);
  if (!lector.ok() || !lector.terminado()) {
    return std::nullopt;
  }
  return config;
}

Bytes a_mano(const ConfigDeLista& config, std::uint8_t cantidad, std::uint8_t categoria) {
  Escritor escritor;
  escritor.escribir_booleano(config.aparecer);
  escritor.escribir_booleano(config.oficial);
  escritor.escribir_booleano(config.oficial_local);
  escritor.escribir_u8(cantidad);
  for (const RelayConocido& relay : config.directorios) {
    escribir_relay(escritor, relay);
  }
  escritor.escribir_texto(config.descripcion, 420);
  escritor.escribir_u8(categoria);
  escribir_etiquetas(escritor, config.etiquetas);
  escribir_pais(escritor, config.pais);
  escritor.escribir_texto(config.ciudad, 64);
  escritor.escribir_texto(config.reglas, 900);
  REQUIRE(escritor.ok());
  return escritor.datos();
}

}

TEST_CASE("ConfigDeListaDeFabricaEsValida") {
  const ConfigDeLista config;
  CHECK(es_config_de_lista_valida(config));
  const Bytes bytes = escrita(config);
  CHECK(bytes == Bytes{0, 1, 0, 0, 0, 0, 5, 0, 0, 0, 0, 0, 0, 0});
  const auto vuelta = leida(bytes);
  REQUIRE(vuelta);
  CHECK_FALSE(vuelta->aparecer);
  CHECK(vuelta->oficial);
  CHECK_FALSE(vuelta->oficial_local);
  CHECK(vuelta->directorios.empty());
  CHECK(vuelta->categoria == Categoria::charla);
  CHECK(escrita(*vuelta) == bytes);
}

TEST_CASE("ConfigDeListaIdaYVuelta") {
  const ConfigDeLista config = config_comun();
  CHECK(es_config_de_lista_valida(config));
  const Bytes bytes = escrita(config);
  const auto vuelta = leida(bytes);
  REQUIRE(vuelta);
  CHECK(vuelta->aparecer);
  CHECK_FALSE(vuelta->oficial);
  CHECK(vuelta->oficial_local);
  REQUIRE(vuelta->directorios.size() == 2);
  CHECK(vuelta->directorios[0].nombre == "Directorio 1");
  CHECK(vuelta->directorios[0].camino.nombre == "directorio1.example.org");
  CHECK(vuelta->directorios[0].camino.direccion.puerto == 7702);
  CHECK(vuelta->directorios[0].huella == huella_de(1));
  CHECK(vuelta->directorios[1].camino.direccion == camino_ip("203.0.113.10:7702").direccion);
  CHECK(vuelta->directorios[1].huella == huella_de(2));
  CHECK(vuelta->descripcion == config.descripcion);
  CHECK(vuelta->categoria == Categoria::shooters);
  CHECK(vuelta->etiquetas == config.etiquetas);
  CHECK(vuelta->pais == "AR");
  CHECK(vuelta->ciudad == "Rosario");
  CHECK(vuelta->reglas == config.reglas);
  CHECK(escrita(*vuelta) == bytes);
  Bytes de_mas = bytes;
  de_mas.push_back(0);
  CHECK_FALSE(leida(de_mas));
  CHECK_FALSE(leida(Bytes(bytes.begin(), bytes.end() - 1)));
  for (std::size_t corte = 0; corte < bytes.size(); corte += 7) {
    CHECK_FALSE(leida(Bytes(bytes.begin(), bytes.begin() + corte)));
  }
}

TEST_CASE("ConfigDeListaOficialLocalIdaYVuelta") {
  ConfigDeLista config;
  config.oficial = false;
  config.oficial_local = true;
  const Bytes bytes = escrita(config);
  CHECK(bytes[0] == 0);
  CHECK(bytes[1] == 0);
  CHECK(bytes[2] == 1);
  const auto vuelta = leida(bytes);
  REQUIRE(vuelta);
  CHECK_FALSE(vuelta->oficial);
  CHECK(vuelta->oficial_local);
  config.aparecer = true;
  config.oficial = true;
  const auto con_todos = leida(escrita(config));
  REQUIRE(con_todos);
  CHECK(con_todos->aparecer);
  CHECK(con_todos->oficial);
  CHECK(con_todos->oficial_local);
  Bytes booleano_raro = bytes;
  booleano_raro[2] = 2;
  CHECK_FALSE(leida(booleano_raro));
  booleano_raro[2] = 1;
  booleano_raro[0] = 7;
  CHECK_FALSE(leida(booleano_raro));
}

TEST_CASE("ConfigDeListaConNueveDirectoriosNoPasa") {
  ConfigDeLista config;
  for (std::uint8_t i = 1; i <= 8; ++i) {
    config.directorios.push_back(directorio_numero(i));
  }
  CHECK(es_config_de_lista_valida(config));
  CHECK_FALSE(no_se_escribe(config));
  const auto ocho = leida(escrita(config));
  REQUIRE(ocho);
  CHECK(ocho->directorios.size() == 8);
  config.directorios.push_back(directorio_numero(9));
  CHECK_FALSE(es_config_de_lista_valida(config));
  CHECK(no_se_escribe(config));
  CHECK_FALSE(leida(a_mano(config, 9, 5)));
  CHECK_FALSE(leida(a_mano(config, 255, 5)));
}

TEST_CASE("ConfigDeListaConDirectorioRepetidoNoPasa") {
  ConfigDeLista config;
  config.directorios = {directorio_numero(1), directorio_numero(2)};
  config.directorios[1].huella = config.directorios[0].huella;
  config.directorios[1].nombre = "Otro nombre";
  CHECK_FALSE(es_config_de_lista_valida(config));
  CHECK(no_se_escribe(config));
  CHECK_FALSE(leida(a_mano(config, 2, 5)));
  config.directorios[1].huella = huella_de(77);
  CHECK(es_config_de_lista_valida(config));
  CHECK(leida(a_mano(config, 2, 5)));
}

TEST_CASE("ConfigDeListaConCategoriaCeroNoPasa") {
  ConfigDeLista config;
  config.categoria = static_cast<Categoria>(0);
  CHECK_FALSE(es_config_de_lista_valida(config));
  CHECK(no_se_escribe(config));
  CHECK_FALSE(leida(a_mano(ConfigDeLista{}, 0, 0)));
  CHECK_FALSE(leida(a_mano(ConfigDeLista{}, 0, 7)));
  CHECK_FALSE(leida(a_mano(ConfigDeLista{}, 0, 255)));
  config.categoria = static_cast<Categoria>(7);
  CHECK_FALSE(es_config_de_lista_valida(config));
  for (std::uint8_t categoria = 1; categoria <= 6; ++categoria) {
    CHECK(leida(a_mano(ConfigDeLista{}, 0, categoria)));
  }
}

TEST_CASE("ConfigDeListaPaisDeUnaLetraNoPasa") {
  for (const char* pais : {"A", "ar", "ARG", "A1", "\xC3\x91\xC3\x91"}) {
    CAPTURE(pais);
    ConfigDeLista config;
    config.pais = pais;
    CHECK_FALSE(es_config_de_lista_valida(config));
    CHECK(no_se_escribe(config));
  }
  Bytes bytes = escrita(ConfigDeLista{});
  REQUIRE(bytes.size() == 14);
  bytes[8] = 'A';
  CHECK_FALSE(leida(bytes));
  bytes[8] = 'A';
  bytes[9] = 'R';
  const auto con_pais = leida(bytes);
  REQUIRE(con_pais);
  CHECK(con_pais->pais == "AR");
  bytes[9] = 0;
  CHECK_FALSE(leida(bytes));
  ConfigDeLista valido;
  valido.pais = "ZZ";
  CHECK(es_config_de_lista_valida(valido));
}

TEST_CASE("ConfigDeListaConCamposDeFichaMalosNoPasa") {
  ConfigDeLista config;
  config.etiquetas = {"a", "b", "c", "d"};
  CHECK_FALSE(es_config_de_lista_valida(config));
  CHECK(no_se_escribe(config));
  config = ConfigDeLista{};
  config.descripcion = "con\nsalto";
  CHECK_FALSE(es_config_de_lista_valida(config));
  config = ConfigDeLista{};
  config.ciudad = "con\ncontrol";
  CHECK_FALSE(es_config_de_lista_valida(config));
  config = ConfigDeLista{};
  config.directorios = {directorio_numero(1)};
  config.directorios[0].camino = camino_nombre("nombre invalido", 7702);
  CHECK(no_se_escribe(config));
}

TEST_CASE("ConfigDeListaMasGrandeMide4396") {
  const Ficha maxima = directorio_de_prueba::ficha_maxima();
  const std::string largo = std::string(63, 'a') + "." + std::string(63, 'b') + "." + std::string(63, 'c') + "." +
                            std::string(61, 'd');
  REQUIRE(largo.size() == 253);
  ConfigDeLista config;
  config.aparecer = true;
  for (std::uint8_t i = 1; i <= 8; ++i) {
    RelayConocido relay;
    relay.nombre = maxima.nombre;
    relay.camino = camino_nombre(largo, static_cast<std::uint16_t>(7700 + i));
    relay.huella = huella_de(i);
    config.directorios.push_back(relay);
  }
  config.descripcion = maxima.descripcion;
  config.categoria = maxima.categoria;
  config.etiquetas = maxima.etiquetas;
  config.pais = maxima.pais;
  config.ciudad = maxima.ciudad;
  config.reglas = maxima.reglas;
  REQUIRE(es_config_de_lista_valida(config));
  const Bytes bytes = escrita(config);
  CHECK(bytes.size() == 4396);
  const auto vuelta = leida(bytes);
  REQUIRE(vuelta);
  CHECK(escrita(*vuelta) == bytes);
}

TEST_CASE("ConfigDeListaConDirectorioEnDireccionMalaNoPasa") {
  ConfigDeLista config;
  config.directorios = {directorio_numero(1)};
  CHECK(es_config_de_lista_valida(config));
  for (const char* malo : {"224.0.0.1:7702", "0.0.0.0:7702", "255.255.255.255:7702", "127.0.0.1:22"}) {
    config.directorios[0].camino = camino_ip(malo);
    CHECK_FALSE(es_config_de_lista_valida(config));
    CHECK(no_se_escribe(config));
  }
  config.directorios[0].camino = camino_nombre("directorio.example.org", 80);
  CHECK_FALSE(es_config_de_lista_valida(config));
  config.directorios[0].camino = camino_ip("127.0.0.1:7702");
  CHECK(es_config_de_lista_valida(config));
}
