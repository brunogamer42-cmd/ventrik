#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "directorio_fichas_de_prueba.h"
#include "common/cifrado/clave.h"
#include "common/protocol/bytes.h"
#include "common/protocol/ficha_firmada.h"
#include "common/protocol/nodo_mensajes.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::protocolo;
using namespace directorio_de_prueba;

namespace {
using HuellaDeNodo = cifrado::Huella::Bytes;

constexpr std::uint64_t kFecha = 1800000000;

template <typename T>
std::vector<std::uint8_t> bytes_de(const T& mensaje) {
  Escritor escritor;
  escribir(escritor, mensaje);
  REQUIRE(escritor.ok());
  return std::move(escritor).soltar();
}

template <typename T>
bool escribe(const T& mensaje) {
  Escritor escritor;
  escribir(escritor, mensaje);
  return escritor.ok();
}

template <typename T>
bool se_lee(const std::vector<std::uint8_t>& bytes, T& mensaje) {
  Lector lector(bytes);
  leer(lector, mensaje);
  return lector.ok();
}

HuellaDeNodo huella_numero(std::size_t numero) {
  HuellaDeNodo huella{};
  huella[0] = static_cast<std::uint8_t>(numero);
  huella[31] = 0x5A;
  return huella;
}

NodoPedirFichas pedido_de(std::size_t cuantas) {
  NodoPedirFichas pedido;
  for (std::size_t i = 0; i < cuantas; ++i) {
    pedido.huellas.push_back(huella_numero(i));
  }
  return pedido;
}

std::vector<std::uint8_t> pedido_a_mano(const NodoPedirFichas& pedido) {
  Escritor escritor;
  escritor.escribir_u8(static_cast<std::uint8_t>(pedido.huellas.size()));
  for (const auto& huella : pedido.huellas) {
    escritor.escribir_bytes(huella);
  }
  return std::move(escritor).soltar();
}

const cifrado::Clave& clave_de_prueba() {
  static const auto clave = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  return *clave;
}

FichaFirmada firmada(std::uint64_t fecha) {
  const auto ficha = firmar_ficha(publica_directa(), clave_de_prueba(), fecha);
  REQUIRE(ficha.has_value());
  return *ficha;
}

NodoFichas fichas_de(std::size_t cuantas) {
  NodoFichas fichas;
  for (std::size_t i = 0; i < cuantas; ++i) {
    fichas.fichas.push_back(firmada(kFecha + i));
  }
  return fichas;
}

std::vector<std::uint8_t> fichas_a_mano(const NodoFichas& fichas) {
  Escritor escritor;
  escritor.escribir_u8(static_cast<std::uint8_t>(fichas.fichas.size()));
  for (const auto& ficha : fichas.fichas) {
    escribir_ficha_firmada(escritor, ficha);
  }
  REQUIRE(escritor.ok());
  return std::move(escritor).soltar();
}
}

TEST_CASE("NodoFichasMensajesPedirIdaYVuelta") {
  const NodoPedirFichas pedido = pedido_de(3);
  const auto bytes = bytes_de(pedido);
  REQUIRE(bytes.size() == 1 + 3 * 32);
  CHECK(bytes == pedido_a_mano(pedido));
  NodoPedirFichas leido;
  REQUIRE(se_lee(bytes, leido));
  CHECK(leido.huellas == pedido.huellas);
  REQUIRE(se_lee(bytes_de(pedido_de(8)), leido));
  CHECK(leido.huellas.size() == 8);
}

TEST_CASE("NodoFichasMensajesPedidoDeNueveNoPasa") {
  const NodoPedirFichas pedido = pedido_de(9);
  CHECK_FALSE(escribe(pedido));
  NodoPedirFichas leido;
  CHECK_FALSE(se_lee(pedido_a_mano(pedido), leido));
  CHECK(leido.huellas.empty());
  CHECK_FALSE(se_lee(std::vector<std::uint8_t>{255}, leido));
}

TEST_CASE("NodoFichasMensajesPedidoVacioNoPasa") {
  CHECK_FALSE(escribe(NodoPedirFichas{}));
  NodoPedirFichas leido;
  CHECK_FALSE(se_lee(std::vector<std::uint8_t>{0}, leido));
  CHECK_FALSE(se_lee(std::vector<std::uint8_t>{}, leido));
}

TEST_CASE("NodoFichasMensajesPedidoCortadoOConSobranteNoPasa") {
  auto cortado = bytes_de(pedido_de(2));
  auto sobrante = cortado;
  cortado.pop_back();
  sobrante.push_back(0);
  NodoPedirFichas leido;
  CHECK_FALSE(se_lee(cortado, leido));
  CHECK(leido.huellas.empty());
  CHECK_FALSE(se_lee(sobrante, leido));
  CHECK(leido.huellas.empty());
}

TEST_CASE("NodoFichasMensajesFichasIdaYVuelta") {
  const NodoFichas fichas = fichas_de(2);
  const auto bytes = bytes_de(fichas);
  CHECK(bytes == fichas_a_mano(fichas));
  NodoFichas leido;
  REQUIRE(se_lee(bytes, leido));
  REQUIRE(leido.fichas.size() == 2);
  for (std::size_t i = 0; i < 2; ++i) {
    CHECK(leido.fichas[i].clave == fichas.fichas[i].clave);
    CHECK(leido.fichas[i].fecha == fichas.fichas[i].fecha);
    CHECK(leido.fichas[i].firma == fichas.fichas[i].firma);
    CHECK(leido.fichas[i].publica.huella == fichas.fichas[i].publica.huella);
    CHECK(es_ficha_firmada_valida(leido.fichas[i], kFecha));
  }
}

TEST_CASE("NodoFichasMensajesSinFichasPasa") {
  const auto bytes = bytes_de(NodoFichas{});
  CHECK(bytes == std::vector<std::uint8_t>{0});
  NodoFichas leido;
  CHECK(se_lee(bytes, leido));
  CHECK(leido.fichas.empty());
}

TEST_CASE("NodoFichasMensajesNueveFichasNoPasan") {
  const NodoFichas fichas = fichas_de(9);
  CHECK_FALSE(escribe(fichas));
  NodoFichas leido;
  CHECK_FALSE(se_lee(fichas_a_mano(fichas), leido));
  CHECK(leido.fichas.empty());
  NodoFichas ocho;
  REQUIRE(se_lee(bytes_de(fichas_de(8)), ocho));
  CHECK(ocho.fichas.size() == 8);
}

TEST_CASE("NodoFichasMensajesFichaRotaCortadaOConSobranteNoPasa") {
  const auto buenos = bytes_de(fichas_de(1));
  auto rota = buenos;
  rota[1] = 0x05;
  auto cortado = buenos;
  cortado.pop_back();
  auto sobrante = buenos;
  sobrante.push_back(0);
  auto cuenta_de_mas = buenos;
  cuenta_de_mas[0] = 2;
  NodoFichas leido;
  CHECK_FALSE(se_lee(rota, leido));
  CHECK(leido.fichas.empty());
  CHECK_FALSE(se_lee(cortado, leido));
  CHECK(leido.fichas.empty());
  CHECK_FALSE(se_lee(sobrante, leido));
  CHECK(leido.fichas.empty());
  CHECK_FALSE(se_lee(cuenta_de_mas, leido));
  CHECK(leido.fichas.empty());
}

TEST_CASE("NodoFichasMensajesCuerpoDeMasNoPasa") {
  auto grande = bytes_de(fichas_de(1));
  grande.resize(kMaximoCuerpoNodo + 1, 0);
  NodoFichas leido;
  CHECK_FALSE(se_lee(grande, leido));
  CHECK(leido.fichas.empty());
}
