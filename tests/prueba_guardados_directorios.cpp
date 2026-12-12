#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <doctest/doctest.h>

#include "client/guardados.h"
#include "common/protocol/bytes.h"
#include "guardados_de_prueba.h"

using ventrik::cifrado::Huella;
using ventrik::cliente::armar_guardados;
using ventrik::cliente::Guardados;
using ventrik::cliente::leer_guardados;
using ventrik::cliente::LecturaGuardados;
using ventrik::cliente::ServidorGuardado;
using ventrik::protocolo::RelayConocido;
using ventrik::protocolo::TipoDeCamino;

namespace {
Huella::Bytes huella_llena(std::uint8_t valor) {
  Huella::Bytes bytes{};
  bytes.fill(valor);
  return bytes;
}

RelayConocido relay(std::string nombre, std::uint32_t ip, std::uint8_t huella) {
  RelayConocido conocido;
  conocido.nombre = std::move(nombre);
  conocido.camino.tipo = TipoDeCamino::ipv4;
  conocido.camino.direccion = {ip, 7703};
  conocido.huella = huella_llena(huella);
  return conocido;
}

Guardados ejemplo() {
  Guardados guardados;
  guardados.tecla_hablar = 0xA4;
  guardados.nombre = "Tano";
  ServidorGuardado servidor;
  servidor.direccion = {0xC0A80099, 7700};
  servidor.huella.fill(0xAB);
  servidor.nombre = "Tano";
  servidor.texto = 3;
  servidor.nombre_canal = "General";
  guardados.servidores = {servidor};
  return guardados;
}

Guardados con_red() {
  Guardados guardados = ejemplo();
  guardados.relays = {relay("Relay de Tano", 0xC0A80001, 0x11), relay("", 0x08080808, 0x22)};
  return guardados;
}

ventrik::cliente::LecturaGuardados leer_sin_tocar(const std::vector<std::uint8_t>& bytes) {
  Guardados guardados;
  guardados.nombre = "sin tocar";
  const LecturaGuardados lectura = leer_guardados(bytes, guardados);
  CHECK(guardados.nombre == "sin tocar");
  return lectura;
}
}

namespace {
void agregar_directorios(Guardados& guardados, std::size_t cuantos) {
  for (std::size_t i = 1; i <= cuantos; ++i) {
    guardados.directorios.push_back(relay("D" + std::to_string(i), 0xC0A80000u + static_cast<std::uint32_t>(i),
                                          static_cast<std::uint8_t>(i)));
  }
}

std::vector<std::uint8_t> con_n_directorios(const std::vector<std::uint8_t>& sin_directorios, std::size_t cuantos) {
  auto copia = sin_directorios;
  copia.back() = static_cast<std::uint8_t>(cuantos);
  Guardados auxiliar;
  agregar_directorios(auxiliar, cuantos);
  for (const auto& directorio : auxiliar.directorios) {
    ventrik::protocolo::Escritor escritor;
    ventrik::protocolo::escribir_relay(escritor, directorio);
    REQUIRE(escritor.ok());
    copia.insert(copia.end(), escritor.datos().begin(), escritor.datos().end());
  }
  return copia;
}
}

TEST_CASE("GuardadosDe13SeLeenSinDirectorios") {
  const auto actual = armar_guardados(con_red());
  REQUIRE(!actual.empty());
  CHECK(actual[4] == 15);
  const auto de_la_13 = prueba::a_la_13(actual);
  CHECK(de_la_13[4] == 13);
  CHECK(de_la_13.size() == actual.size() - 1 - 8 * con_red().servidores.size());
  Guardados leidos;
  REQUIRE(leer_guardados(de_la_13, leidos) == LecturaGuardados::leidos);
  CHECK(leidos.directorios.empty());
  CHECK(leidos.relays.size() == 2);
  CHECK(armar_guardados(leidos) == actual);
  auto con_cola = de_la_13;
  con_cola.push_back(0);
  CHECK(leer_sin_tocar(con_cola) == LecturaGuardados::danados);
  auto del_futuro = actual;
  del_futuro[4] = 16;
  CHECK(leer_sin_tocar(del_futuro) == LecturaGuardados::version_nueva);
}

TEST_CASE("GuardadosConDirectoriosIdaYVuelta") {
  Guardados guardados = con_red();
  guardados.directorios = {relay("Directorio de Bruno", 0xC0A80009, 0x31), relay("", 0xC0A80007, 0x32)};
  const auto bytes = armar_guardados(guardados);
  REQUIRE(!bytes.empty());
  Guardados leidos;
  REQUIRE(leer_guardados(bytes, leidos) == LecturaGuardados::leidos);
  REQUIRE(leidos.directorios.size() == 2);
  CHECK(leidos.directorios[0].nombre == "Directorio de Bruno");
  CHECK(leidos.directorios[0].huella == huella_llena(0x31));
  CHECK(leidos.directorios[1].nombre.empty());
  CHECK(leidos.directorios[1].huella == huella_llena(0x32));
  CHECK(leidos.relays.size() == 2);
  CHECK(leidos.relays[0].huella == huella_llena(0x11));
  CHECK(armar_guardados(leidos) == bytes);
  auto con_cola = bytes;
  con_cola.push_back(0);
  CHECK(leer_sin_tocar(con_cola) == LecturaGuardados::danados);
  auto cortado = bytes;
  cortado.pop_back();
  CHECK(leer_sin_tocar(cortado) == LecturaGuardados::danados);
}

TEST_CASE("GuardadosConNueveDirectoriosDanados") {
  Guardados ocho = con_red();
  agregar_directorios(ocho, ventrik::protocolo::kMaximoDirectoriosAgregados);
  CHECK(!armar_guardados(ocho).empty());
  Guardados nueve = con_red();
  agregar_directorios(nueve, ventrik::protocolo::kMaximoDirectoriosAgregados + 1);
  CHECK(armar_guardados(nueve).empty());
  Guardados repetidos = con_red();
  repetidos.directorios = {relay("A", 0xC0A80001, 5), relay("B", 0xC0A80002, 5)};
  CHECK(armar_guardados(repetidos).empty());
  Guardados sin_huella = con_red();
  sin_huella.directorios = {relay("A", 0xC0A80001, 0)};
  CHECK(armar_guardados(sin_huella).empty());
  Guardados de_multicast = con_red();
  de_multicast.directorios = {relay("A", 0xE0000001, 5)};
  CHECK(armar_guardados(de_multicast).empty());
  const auto bytes = armar_guardados(con_red());
  REQUIRE(!bytes.empty());
  REQUIRE(bytes.back() == 0);
  Guardados leidos;
  CHECK(leer_guardados(con_n_directorios(bytes, ventrik::protocolo::kMaximoDirectoriosAgregados), leidos) ==
        LecturaGuardados::leidos);
  CHECK(leidos.directorios.size() == ventrik::protocolo::kMaximoDirectoriosAgregados);
  CHECK(leer_sin_tocar(con_n_directorios(bytes, ventrik::protocolo::kMaximoDirectoriosAgregados + 1)) ==
        LecturaGuardados::danados);
}

TEST_CASE("OficialApagadoSeRecuerda") {
  using ventrik::cliente::Ajuste;
  CHECK(static_cast<int>(Ajuste::directorio_oficial) == 100);
  CHECK(ventrik::cliente::kDirectorioOficialDeFabrica == 1);
  Guardados guardados = ejemplo();
  CHECK(ventrik::cliente::ajuste_o(guardados, Ajuste::directorio_oficial,
                                   ventrik::cliente::kDirectorioOficialDeFabrica) == 1);
  ventrik::cliente::poner_ajuste(guardados, Ajuste::directorio_oficial, 0);
  const auto bytes = armar_guardados(guardados);
  REQUIRE(!bytes.empty());
  Guardados leidos;
  REQUIRE(leer_guardados(bytes, leidos) == LecturaGuardados::leidos);
  CHECK(ventrik::cliente::ajuste_u8(leidos, Ajuste::directorio_oficial) == std::optional<std::uint8_t>(0));
  CHECK(ventrik::cliente::ajuste_o(leidos, Ajuste::directorio_oficial,
                                   ventrik::cliente::kDirectorioOficialDeFabrica) == 0);
  CHECK(leidos.directorios.empty());
  ventrik::cliente::poner_ajuste(guardados, Ajuste::directorio_oficial, 2);
  CHECK(armar_guardados(guardados).empty());
}

TEST_CASE("GuardadosOficialLocalSeRecuerda") {
  using ventrik::cliente::Ajuste;
  CHECK(static_cast<int>(Ajuste::directorio_oficial_local) == 101);
  CHECK(ventrik::cliente::kDirectorioOficialLocalDeFabrica == 0);
  Guardados guardados = ejemplo();
  CHECK(ventrik::cliente::ajuste_o(guardados, Ajuste::directorio_oficial_local,
                                   ventrik::cliente::kDirectorioOficialLocalDeFabrica) == 0);
  ventrik::cliente::poner_ajuste(guardados, Ajuste::directorio_oficial_local, 1);
  const auto bytes = armar_guardados(guardados);
  REQUIRE(!bytes.empty());
  Guardados leidos;
  REQUIRE(leer_guardados(bytes, leidos) == LecturaGuardados::leidos);
  CHECK(ventrik::cliente::ajuste_u8(leidos, Ajuste::directorio_oficial_local) == std::optional<std::uint8_t>(1));
  CHECK(leidos.directorios.empty());
  ventrik::cliente::poner_ajuste(guardados, Ajuste::directorio_oficial_local, 2);
  CHECK(armar_guardados(guardados).empty());
}
