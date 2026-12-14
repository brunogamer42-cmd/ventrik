#include <algorithm>
#include <cstdint>
#include <optional>
#include <variant>
#include <string>
#include <vector>

#include <gsl/gsl>

#include "caminos_de_prueba.h"
#include "common/protocol/directorio_config.h"
#include "common/protocol/lista_del_servidor.h"
#include "common/protocol/pedidos.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;
using caminos_de_prueba::huella_de;

namespace {
using Bytes = std::vector<std::uint8_t>;

ConfigDeLista lista_de_prueba() {
  ConfigDeLista lista;
  lista.aparecer = true;
  lista.descripcion = "Charla de amigos";
  lista.etiquetas = {"voz", "amigos"};
  lista.pais = "AR";
  lista.ciudad = "Rosario";
  lista.reglas = "Se amable";
  lista.directorios = {caminos_de_prueba::relay_de_prueba()};
  return lista;
}

template <typename Mensaje>
Bytes cuerpo_de(const Mensaje& mensaje) {
  Escritor escritor;
  escribir(escritor, mensaje);
  REQUIRE(escritor.ok());
  return escritor.datos();
}

Bytes con_estados(std::uint8_t cantidad, std::uint8_t estado, std::uint8_t motivo, std::uint8_t estados_escritos) {
  Escritor escritor;
  escribir_config_de_lista(escritor, lista_de_prueba());
  escritor.escribir_u8(cantidad);
  for (std::uint8_t i = 0; i < estados_escritos; ++i) {
    const auto huella = huella_de(i);
    escritor.escribir_bytes(huella);
    escritor.escribir_u8(estado);
    escritor.escribir_u8(motivo);
    escritor.escribir_u32(30);
  }
  REQUIRE(escritor.ok());
  return escritor.datos();
}

std::optional<ConfigDeListaDelServidor> leida(const Bytes& bytes) {
  return leer_mensaje<ConfigDeListaDelServidor>(gsl::span<const std::uint8_t>(bytes));
}
}

TEST_CASE("ConfigDeListaDelServidorIdaYVuelta") {
  ConfigDeListaDelServidor mensaje;
  mensaje.config = lista_de_prueba();
  EstadoEnDirectorio uno;
  uno.huella = huella_de(1);
  uno.estado = EstadoDeLista::negado;
  uno.motivo = MotivoDirectorio::nombre_de_fabrica;
  uno.segundos = 3600;
  EstadoEnDirectorio otro;
  otro.huella = huella_de(2);
  otro.estado = EstadoDeLista::listado;
  mensaje.estados = {uno, otro};
  const auto bytes = cuerpo_de(mensaje);
  const auto leido = leida(bytes);
  REQUIRE(leido);
  REQUIRE(leido->estados.size() == 2);
  CHECK(leido->estados[0].huella == huella_de(1));
  CHECK(leido->estados[0].estado == EstadoDeLista::negado);
  CHECK(leido->estados[0].motivo == MotivoDirectorio::nombre_de_fabrica);
  CHECK(leido->estados[0].segundos == 3600);
  CHECK(leido->estados[1].huella == huella_de(2));
  CHECK(leido->estados[1].estado == EstadoDeLista::listado);
  CHECK_FALSE(leido->estados[1].motivo.has_value());
  CHECK(cuerpo_de(*leido) == bytes);

  CambiarConfigDeLista cambio;
  cambio.config = lista_de_prueba();
  const auto cambio_bytes = cuerpo_de(cambio);
  const auto cambio_leido = leer_mensaje<CambiarConfigDeLista>(gsl::span<const std::uint8_t>(cambio_bytes));
  REQUIRE(cambio_leido);
  CHECK(cuerpo_de(*cambio_leido) == cambio_bytes);

  const auto pedir_bytes = cuerpo_de(PedirConfigDeLista{});
  CHECK(pedir_bytes.empty());
  CHECK(leer_mensaje<PedirConfigDeLista>(gsl::span<const std::uint8_t>(pedir_bytes)));
  const Bytes uno_solo{0};
  CHECK_FALSE(leer_mensaje<PedirConfigDeLista>(gsl::span<const std::uint8_t>(uno_solo)));
}

TEST_CASE("EstadoFueraDeRangoNoPasa") {
  CHECK(leida(con_estados(1, 4, 0, 1)));
  CHECK_FALSE(leida(con_estados(1, 0, 0, 1)));
  CHECK_FALSE(leida(con_estados(1, static_cast<std::uint8_t>(kUltimoEstadoDeLista + 1), 0, 1)));
  CHECK_FALSE(leida(con_estados(1, 255, 0, 1)));
}

TEST_CASE("MotivoFueraDeRangoNoPasa") {
  CHECK(leida(con_estados(1, 5, kUltimoMotivoDirectorio, 1)));
  CHECK_FALSE(leida(con_estados(1, 5, static_cast<std::uint8_t>(kUltimoMotivoDirectorio + 1), 1)));
  CHECK_FALSE(leida(con_estados(1, 5, 255, 1)));
}

TEST_CASE("MasDeNueveEstadosNoPasa") {
  CHECK(leida(con_estados(9, 4, 0, 9)));
  CHECK_FALSE(leida(con_estados(10, 4, 0, 10)));
  CHECK_FALSE(leida(con_estados(2, 4, 0, 1)));
}

TEST_CASE("ConfigInvalidaNoPasa") {
  CambiarConfigDeLista cambio;
  cambio.config = lista_de_prueba();
  auto bytes = cuerpo_de(cambio);
  const Bytes pais{'A', 'R'};
  const auto lugar = std::search(bytes.begin(), bytes.end(), pais.begin(), pais.end());
  REQUIRE(lugar != bytes.end());
  *lugar = 'a';
  CHECK_FALSE(leer_mensaje<CambiarConfigDeLista>(gsl::span<const std::uint8_t>(bytes)));
  const Bytes cortado(bytes.begin(), bytes.end() - 1);
  CHECK_FALSE(leer_mensaje<CambiarConfigDeLista>(gsl::span<const std::uint8_t>(cortado)));
}

TEST_CASE("OficialEsElDeDuckdns") {
  const auto enlace = leer_enlace(kEnlaceDirectorioOficial, ReglasDeEnlace{});
  REQUIRE(enlace.has_value());
  const auto* directorio = std::get_if<EnlaceDeDirectorio>(&*enlace);
  REQUIRE(directorio != nullptr);
  CHECK(directorio->camino.tipo == TipoDeCamino::nombre);
  CHECK(directorio->camino.nombre == "ventrik-oficial.duckdns.org");
  CHECK_FALSE(directorio_oficial().has_value());
}

TEST_CASE("RelayEnUsoSoloConRelays") {
  ConfigDeRed red;
  CHECK_FALSE(relay_en_uso(red));
  red.usar_relay = true;
  CHECK_FALSE(relay_en_uso(red));
  red.relays = {caminos_de_prueba::relay_de_prueba()};
  CHECK(relay_en_uso(red));
  red.usar_relay = false;
  CHECK_FALSE(relay_en_uso(red));
}
