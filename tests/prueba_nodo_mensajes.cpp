#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "common/protocol/bytes.h"
#include "common/protocol/nodo_mensajes.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::protocolo;

namespace {
using HuellaDeNodo = cifrado::Huella::Bytes;
using Entradas = std::vector<EntradaDeIndiceDeNodo>;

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

HuellaDeNodo huella_en(std::size_t cajon, std::size_t numero) {
  HuellaDeNodo huella{};
  huella[0] = static_cast<std::uint8_t>(cajon << 2);
  huella[30] = static_cast<std::uint8_t>(numero >> 8);
  huella[31] = static_cast<std::uint8_t>(numero);
  return huella;
}

NodoIndice indice_de(std::size_t cajon, std::size_t cuantas) {
  NodoIndice indice;
  indice.cajon = static_cast<std::uint8_t>(cajon);
  for (std::size_t i = 0; i < cuantas; ++i) {
    indice.entradas.push_back(EntradaDeIndiceDeNodo{huella_en(cajon, i), kFecha + i});
  }
  return indice;
}

std::vector<std::uint8_t> indice_a_mano(std::size_t cajon, const Entradas& entradas) {
  Escritor escritor;
  escritor.escribir_u8(static_cast<std::uint8_t>(cajon));
  escritor.escribir_u16(static_cast<std::uint16_t>(entradas.size()));
  for (const auto& entrada : entradas) {
    escritor.escribir_bytes(entrada.huella);
    escritor.escribir_u64(entrada.fecha);
  }
  return std::move(escritor).soltar();
}

bool mismas(const Entradas& a, const Entradas& b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (a[i].huella != b[i].huella || a[i].fecha != b[i].fecha) {
      return false;
    }
  }
  return true;
}

NodoHola hola_de_prueba() {
  NodoHola hola;
  hola.ahora = kFecha;
  hola.fichas = 7;
  for (std::size_t i = 0; i < kCajonesDeNodo; ++i) {
    hola.resumenes[i] = 0x0102030405060708ULL * (i + 1);
  }
  return hola;
}
}

TEST_CASE("NodoMensajesHolaIdaYVuelta") {
  const NodoHola hola = hola_de_prueba();
  const auto bytes = bytes_de(hola);
  REQUIRE(bytes.size() == 526);
  CHECK(bytes[0] == 1);
  CHECK(bytes[1] == 0);
  CHECK(bytes[12] == 7);
  CHECK(bytes[13] == 0);
  CHECK(bytes[14] == 0x08);
  CHECK(bytes[21] == 0x01);
  NodoHola leido;
  REQUIRE(se_lee(bytes, leido));
  CHECK(leido.protocolo_minimo == 1);
  CHECK(leido.protocolo_maximo == 1);
  CHECK(leido.ahora == kFecha);
  CHECK(leido.fichas == 7);
  CHECK(leido.resumenes == hola.resumenes);
}

TEST_CASE("NodoMensajesHolaCortadoOConSobranteNoPasa") {
  auto cortado = bytes_de(hola_de_prueba());
  auto sobrante = cortado;
  cortado.pop_back();
  sobrante.push_back(0);
  NodoHola leido;
  CHECK_FALSE(se_lee(cortado, leido));
  CHECK(leido.ahora == 0);
  CHECK_FALSE(se_lee(sobrante, leido));
  CHECK(leido.ahora == 0);
  CHECK_FALSE(se_lee(std::vector<std::uint8_t>{}, leido));
}

TEST_CASE("NodoMensajesCajonesIdaYVuelta") {
  NodoCajones cajones;
  cajones.ahora = kFecha;
  cajones.fichas = 300;
  cajones.mascara = 0x8000000000000001ULL;
  const auto bytes = bytes_de(cajones);
  REQUIRE(bytes.size() == 20);
  CHECK(bytes.size() < bytes_de(hola_de_prueba()).size());
  NodoCajones leido;
  REQUIRE(se_lee(bytes, leido));
  CHECK(leido.protocolo == 1);
  CHECK(leido.ahora == kFecha);
  CHECK(leido.fichas == 300);
  CHECK(leido.mascara == 0x8000000000000001ULL);
}

TEST_CASE("NodoMensajesCajonesCortadoOConSobranteNoPasa") {
  NodoCajones cajones;
  cajones.mascara = 5;
  auto cortado = bytes_de(cajones);
  auto sobrante = cortado;
  cortado.pop_back();
  sobrante.push_back(0);
  NodoCajones leido;
  CHECK_FALSE(se_lee(cortado, leido));
  CHECK_FALSE(se_lee(sobrante, leido));
  CHECK(leido.mascara == 0);
}

TEST_CASE("NodoMensajesIndiceIdaYVuelta") {
  const NodoIndice indice = indice_de(5, 3);
  const auto bytes = bytes_de(indice);
  REQUIRE(bytes.size() == 1 + 2 + 3 * 40);
  CHECK(bytes == indice_a_mano(5, indice.entradas));
  NodoIndice leido;
  REQUIRE(se_lee(bytes, leido));
  CHECK(leido.cajon == 5);
  CHECK(mismas(leido.entradas, indice.entradas));
  NodoIndice vacio;
  REQUIRE(se_lee(bytes_de(indice_de(63, 0)), vacio));
  CHECK(vacio.cajon == 63);
  CHECK(vacio.entradas.empty());
}

TEST_CASE("NodoMensajesIndiceDe128Pasa") {
  const NodoIndice indice = indice_de(9, 128);
  NodoIndice leido;
  REQUIRE(se_lee(bytes_de(indice), leido));
  CHECK(leido.entradas.size() == 128);
  CHECK(mismas(leido.entradas, indice.entradas));
}

TEST_CASE("NodoMensajesIndiceDe129NoPasa") {
  const NodoIndice indice = indice_de(9, 129);
  CHECK_FALSE(escribe(indice));
  NodoIndice leido;
  CHECK_FALSE(se_lee(indice_a_mano(9, indice.entradas), leido));
  CHECK(leido.entradas.empty());
  Escritor solo_cantidad;
  solo_cantidad.escribir_u8(9);
  solo_cantidad.escribir_u16(65535);
  CHECK_FALSE(se_lee(std::move(solo_cantidad).soltar(), leido));
}

TEST_CASE("NodoMensajesCajonSesentaYCuatroNoPasa") {
  NodoIndice indice;
  indice.cajon = 64;
  CHECK_FALSE(escribe(indice));
  indice.cajon = 255;
  CHECK_FALSE(escribe(indice));
  NodoIndice leido;
  CHECK_FALSE(se_lee(indice_a_mano(64, Entradas{}), leido));
  CHECK_FALSE(se_lee(indice_a_mano(255, Entradas{}), leido));
  CHECK(se_lee(indice_a_mano(63, Entradas{}), leido));
}

TEST_CASE("NodoMensajesIndiceDesordenadoNoPasa") {
  NodoIndice desordenado = indice_de(7, 3);
  std::swap(desordenado.entradas[0], desordenado.entradas[2]);
  CHECK_FALSE(escribe(desordenado));
  NodoIndice leido;
  CHECK_FALSE(se_lee(indice_a_mano(7, desordenado.entradas), leido));
  CHECK(leido.entradas.empty());
  NodoIndice repetido = indice_de(7, 2);
  repetido.entradas[1].huella = repetido.entradas[0].huella;
  CHECK_FALSE(escribe(repetido));
  CHECK_FALSE(se_lee(indice_a_mano(7, repetido.entradas), leido));
}

TEST_CASE("NodoMensajesIndiceConHuellaDeOtroCajonNoPasa") {
  NodoIndice indice = indice_de(7, 2);
  indice.entradas[1].huella = huella_en(8, 0);
  CHECK_FALSE(escribe(indice));
  NodoIndice leido;
  CHECK_FALSE(se_lee(indice_a_mano(7, indice.entradas), leido));
  NodoIndice con_bits_bajos = indice_de(7, 1);
  con_bits_bajos.entradas[0].huella[0] = static_cast<std::uint8_t>((7 << 2) | 3);
  CHECK(escribe(con_bits_bajos));
  CHECK(se_lee(indice_a_mano(7, con_bits_bajos.entradas), leido));
}

TEST_CASE("NodoMensajesIndiceCortadoOConSobranteNoPasa") {
  auto cortado = bytes_de(indice_de(3, 2));
  auto sobrante = cortado;
  cortado.pop_back();
  sobrante.push_back(0);
  NodoIndice leido;
  CHECK_FALSE(se_lee(cortado, leido));
  CHECK(leido.entradas.empty());
  CHECK_FALSE(se_lee(sobrante, leido));
  CHECK(leido.entradas.empty());
  const std::vector<std::uint8_t> sin_huella{3, 1, 0, 0xAA};
  CHECK_FALSE(se_lee(sin_huella, leido));

  CHECK(leido.entradas.empty());
  auto segunda_cortada = bytes_de(indice_de(3, 2));
  segunda_cortada.resize(3 + 40 + 10);
  CHECK_FALSE(se_lee(segunda_cortada, leido));
  CHECK(leido.entradas.empty());
}

TEST_CASE("NodoMensajesListoVacio") {
  const auto bytes = bytes_de(NodoListo{});
  CHECK(bytes.empty());
  NodoListo leido;
  CHECK(se_lee(bytes, leido));
  CHECK_FALSE(se_lee(std::vector<std::uint8_t>{0}, leido));
}
