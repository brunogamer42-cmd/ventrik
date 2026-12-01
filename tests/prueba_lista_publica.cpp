#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "caminos_de_prueba.h"
#include "common/plegado.h"
#include "server/lista_publica.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::servidor;
using caminos_de_prueba::huella_de;
using caminos_de_prueba::ip;
using protocolo::ConfigDeLista;
using protocolo::ConfigDeRed;
using protocolo::EstadoDeLista;
using protocolo::RelayConocido;

namespace {
RelayConocido directorio_de_prueba(std::uint8_t semilla, const char* host) {
  RelayConocido directorio;
  directorio.nombre = host;
  directorio.camino = caminos_de_prueba::camino_nombre(host, red::kPuertoDirectorio);
  directorio.huella = huella_de(semilla);
  return directorio;
}

RelayConocido oficial_de_prueba() { return directorio_de_prueba(200, "oficial.ventrik.example"); }

ConfigDeLista lista_de_prueba() {
  ConfigDeLista lista;
  lista.aparecer = true;
  lista.descripcion = "Charla de amigos";
  lista.etiquetas = {"voz", "amigos"};
  lista.pais = "AR";
  lista.ciudad = "Rosario";
  lista.reglas = "Se amable";
  return lista;
}

DatosParaLista datos_de_prueba() {
  DatosParaLista datos;
  datos.nombre = "Casa de Ana";
  datos.puerto = 7700;
  datos.personas = 2;
  datos.tope = 20;
  datos.canales = {protocolo::CanalDeFicha{"General", 2}};
  return datos;
}

ConfigDeRed red_con_relay() {
  ConfigDeRed red;
  red.usar_relay = true;
  red.relays = {caminos_de_prueba::relay_de_prueba()};
  return red;
}
}

TEST_CASE("SinAparecerNoHayDirectorios") {
  auto lista = lista_de_prueba();
  lista.aparecer = false;
  lista.directorios = {directorio_de_prueba(1, "uno.ventrik.example")};
  CHECK(directorios_para_anotar(lista, oficial_de_prueba(), std::nullopt).empty());
}

TEST_CASE("OficialYAgregadosSinRepetir") {
  auto lista = lista_de_prueba();
  const auto oficial = oficial_de_prueba();
  const auto uno = directorio_de_prueba(1, "uno.ventrik.example");
  const auto dos = directorio_de_prueba(2, "dos.ventrik.example");
  lista.directorios = {uno, oficial, dos, uno};
  const auto elegidos = directorios_para_anotar(lista, oficial, std::nullopt);
  REQUIRE(elegidos.size() == 3);
  CHECK(elegidos[0].huella == oficial.huella);
  CHECK(elegidos[1].huella == uno.huella);
  CHECK(elegidos[2].huella == dos.huella);
}

TEST_CASE("OficialLocalVaPorEstaPc") {
  auto lista = lista_de_prueba();
  lista.oficial_local = true;
  const auto oficial = oficial_de_prueba();
  const auto elegidos = directorios_para_anotar(lista, oficial, std::nullopt);
  REQUIRE(elegidos.size() == 1);
  CHECK(elegidos[0].huella == oficial.huella);
  CHECK(elegidos[0].camino.tipo == protocolo::TipoDeCamino::ipv4);
  CHECK(red::misma_ip(elegidos[0].camino.direccion, ip("127.0.0.1:7702")));
  CHECK(elegidos[0].camino.direccion.puerto == red::kPuertoDirectorio);
  CHECK(elegidos[0].camino.nombre.empty());
}

TEST_CASE("OficialLocalConPlacaElegidaSaleDesdeLaPlaca") {
  auto lista = lista_de_prueba();
  lista.oficial_local = true;
  const auto oficial = oficial_de_prueba();
  const auto placa = ip("192.168.1.20:7700");
  const auto elegidos = directorios_para_anotar(lista, oficial, placa);
  REQUIRE(elegidos.size() == 1);
  CHECK(elegidos[0].huella == oficial.huella);
  CHECK(elegidos[0].camino.tipo == protocolo::TipoDeCamino::ipv4);
  CHECK(red::misma_ip(elegidos[0].camino.direccion, ip("192.168.1.20:7702")));
  CHECK(elegidos[0].camino.direccion.puerto == red::kPuertoDirectorio);
  const auto sin_ipv4 = directorios_para_anotar(lista, oficial, ip("[2001:db8::1]:7700"));
  REQUIRE(sin_ipv4.size() == 1);
  CHECK(red::misma_ip(sin_ipv4[0].camino.direccion, ip("127.0.0.1:7702")));
}

TEST_CASE("OficialVacioNoSeContacta") {
  auto lista = lista_de_prueba();
  const auto uno = directorio_de_prueba(1, "uno.ventrik.example");
  lista.directorios = {uno};
  const auto elegidos = directorios_para_anotar(lista, std::nullopt, std::nullopt);
  REQUIRE(elegidos.size() == 1);
  CHECK(elegidos[0].huella == uno.huella);
  lista.directorios.clear();
  CHECK(directorios_para_anotar(lista, std::nullopt, std::nullopt).empty());
}

TEST_CASE("DirectoriosSoloLosElegidos") {
  auto lista = lista_de_prueba();
  lista.oficial = false;
  const auto uno = directorio_de_prueba(1, "uno.ventrik.example");
  const auto dos = directorio_de_prueba(2, "dos.ventrik.example");
  lista.directorios = {uno, dos};
  const auto elegidos = directorios_para_anotar(lista, oficial_de_prueba(), std::nullopt);
  REQUIRE(elegidos.size() == 2);
  CHECK(elegidos[0].huella == uno.huella);
  CHECK(elegidos[1].huella == dos.huella);
}

TEST_CASE("NombreDeFabricaNoArmaFicha") {
  auto datos = datos_de_prueba();
  datos.nombre = "Mi servidor";
  REQUIRE(es_nombre_de_fabrica(datos.nombre));
  const auto armada = armar_ficha_anotada(datos, lista_de_prueba(), ConfigDeRed{}, std::nullopt, protocolo::kSinMedir);
  CHECK_FALSE(armada.ficha.has_value());
  CHECK(armada.si_no_hay == EstadoDeLista::nombre_de_fabrica);
  auto apagada = lista_de_prueba();
  apagada.aparecer = false;
  const auto sin_aparecer =
      armar_ficha_anotada(datos_de_prueba(), apagada, ConfigDeRed{}, std::nullopt, protocolo::kSinMedir);
  CHECK_FALSE(sin_aparecer.ficha.has_value());
  CHECK(sin_aparecer.si_no_hay == EstadoDeLista::esperando);
}

TEST_CASE("FichaLlevaLosDatosDeLaLista") {
  const auto armada =
      armar_ficha_anotada(datos_de_prueba(), lista_de_prueba(), ConfigDeRed{}, std::nullopt, protocolo::kSinMedir);
  REQUIRE(armada.ficha.has_value());
  const auto& ficha = *armada.ficha;
  CHECK(ficha.ficha.nombre == "Casa de Ana");
  CHECK(ficha.ficha.descripcion == "Charla de amigos");
  CHECK(ficha.ficha.etiquetas == std::vector<std::string>{"voz", "amigos"});
  CHECK(ficha.ficha.pais == "AR");
  CHECK(ficha.ficha.ciudad == "Rosario");
  CHECK(ficha.ficha.reglas == "Se amable");
  CHECK(ficha.ficha.personas == 2);
  CHECK(ficha.ficha.tope == 20);
  REQUIRE(ficha.ficha.canales.size() == 1);
  CHECK(ficha.ficha.canales[0].nombre == "General");
  CHECK(ficha.puerto == 7700);
  CHECK_FALSE(ficha.relay.has_value());
  CHECK(ficha.ms_al_relay == protocolo::kSinMedir);
}

TEST_CASE("ConRelayEnUsoFichaSinPuerto") {
  const auto red = red_con_relay();
  const auto armada =
      armar_ficha_anotada(datos_de_prueba(), lista_de_prueba(), red, red.relays[0].huella, 40);
  REQUIRE(armada.ficha.has_value());
  CHECK(armada.ficha->puerto == 0);
  REQUIRE(armada.ficha->relay.has_value());
  CHECK(armada.ficha->relay->huella == red.relays[0].huella);
  CHECK(armada.ficha->relay->camino.tipo == protocolo::TipoDeCamino::nombre);
  CHECK(armada.ficha->ms_al_relay == 40);
}

TEST_CASE("RelayEnUsoSinAnotarNoArmaFicha") {
  const auto red = red_con_relay();
  const auto sin_anotar =
      armar_ficha_anotada(datos_de_prueba(), lista_de_prueba(), red, std::nullopt, protocolo::kSinMedir);
  CHECK_FALSE(sin_anotar.ficha.has_value());
  CHECK(sin_anotar.si_no_hay == EstadoDeLista::esperando_relay);
  const auto en_otro =
      armar_ficha_anotada(datos_de_prueba(), lista_de_prueba(), red, huella_de(77), protocolo::kSinMedir);
  CHECK_FALSE(en_otro.ficha.has_value());
  CHECK(en_otro.si_no_hay == EstadoDeLista::esperando_relay);
}

TEST_CASE("RelayMarcadoSinRelaysVaConPuerto") {
  ConfigDeRed red;
  red.usar_relay = true;
  const auto armada =
      armar_ficha_anotada(datos_de_prueba(), lista_de_prueba(), red, std::nullopt, protocolo::kSinMedir);
  REQUIRE(armada.ficha.has_value());
  CHECK(armada.ficha->puerto == 7700);
  CHECK_FALSE(armada.ficha->relay.has_value());
}

TEST_CASE("FichaInvalidaNoSeArma") {
  auto datos = datos_de_prueba();
  datos.puerto = 80;
  const auto armada = armar_ficha_anotada(datos, lista_de_prueba(), ConfigDeRed{}, std::nullopt, protocolo::kSinMedir);
  CHECK_FALSE(armada.ficha.has_value());
  CHECK(armada.si_no_hay == EstadoDeLista::ficha_invalida);
}

TEST_CASE("MismaFichaIgnoraSoloElPing") {
  const auto red = red_con_relay();
  const auto a = armar_ficha_anotada(datos_de_prueba(), lista_de_prueba(), red, red.relays[0].huella, 40);
  REQUIRE(a.ficha.has_value());
  auto b = *a.ficha;
  b.ms_al_relay = 90;
  CHECK(misma_ficha_sin_ms(*a.ficha, b));
  b.ficha.personas = 3;
  CHECK_FALSE(misma_ficha_sin_ms(*a.ficha, b));
  b = *a.ficha;
  b.ficha.canales[0].personas = 1;
  CHECK_FALSE(misma_ficha_sin_ms(*a.ficha, b));
  b = *a.ficha;
  b.ficha.descripcion = "Otra";
  CHECK_FALSE(misma_ficha_sin_ms(*a.ficha, b));
}
