#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <gsl/gsl>

#include "directorio_de_prueba.h"
#include "common/protocol/bytes.h"
#include "common/protocol/directorio_ficha.h"
#include "common/protocol/marcos.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;
using namespace directorio_de_prueba;

namespace {

constexpr std::size_t kFichaMaxima = 66 + 422 + 1 + 151 + 2 + 66 + 2 + 2 + 1 + 1 + 1633 + 902;
constexpr std::size_t kCaminoMaximo = 258;
constexpr std::size_t kRelayDeFichaMaximo = kCaminoMaximo + 32;
constexpr std::size_t kPublicaMaxima = 32 + 2 + kFichaMaxima + 1 + kRelayDeFichaMaximo + 2;
constexpr std::size_t kReporteMaximo = 32 + 8 + 1 + 1 + 4002 + 6 + 1 + 66 + 66 + 4 + 32770 + 130;
constexpr std::size_t kPingPublico = 48;
constexpr std::size_t kPongPublico = 18;
static_assert(kFichaMaxima == 3249, "ficha maxima");
static_assert(kPublicaMaxima == 3576 && kPublicaMaxima <= kMaximoBytesFicha, "ficha publica maxima");
static_assert(kPongPublico < kPingPublico, "pong menor que ping");
static_assert(kReporteMaximo == 37087 && kReporteMaximo <= kMaximoBytesReporte && kMaximoBytesReporte < kMaximoCuerpo,
              "reporte maximo");

Bytes escrita(const Ficha& ficha) {
  Escritor escritor;
  escribir_ficha(escritor, ficha);
  REQUIRE(escritor.ok());
  return escritor.datos();
}

bool no_se_escribe(const Ficha& ficha) {
  Escritor escritor;
  escribir_ficha(escritor, ficha);
  return !escritor.ok();
}

bool se_lee(const Bytes& bytes, Ficha* destino = nullptr) {
  Lector lector(bytes);
  Ficha ficha;
  leer_ficha(lector, ficha);
  if (destino != nullptr) {
    *destino = ficha;
  }
  return lector.terminado();
}

Bytes a_mano(const Ficha& ficha, std::uint8_t categoria, const std::string& pais, std::uint8_t acceso,
             std::uint8_t nivel) {
  Escritor escritor;
  escritor.escribir_texto(ficha.nombre, 4000);
  escritor.escribir_texto(ficha.descripcion, 4000);
  escritor.escribir_u8(categoria);
  escritor.escribir_u8(static_cast<std::uint8_t>(ficha.etiquetas.size()));
  for (const std::string& etiqueta : ficha.etiquetas) {
    escritor.escribir_texto(etiqueta, 4000);
  }
  for (const char letra : pais) {
    escritor.escribir_u8(static_cast<std::uint8_t>(letra));
  }
  escritor.escribir_texto(ficha.ciudad, 4000);
  escritor.escribir_u16(ficha.personas);
  escritor.escribir_u16(ficha.tope);
  escritor.escribir_u8(acceso);
  escritor.escribir_u8(nivel);
  escritor.escribir_u8(static_cast<std::uint8_t>(ficha.canales.size()));
  for (const CanalDeFicha& canal : ficha.canales) {
    escritor.escribir_texto(canal.nombre, 4000);
    escritor.escribir_u16(canal.personas);
  }
  escritor.escribir_texto(ficha.reglas, 4000);
  REQUIRE(escritor.ok());
  return escritor.datos();
}

Bytes a_mano(const Ficha& ficha) {
  const std::uint8_t acceso = static_cast<std::uint8_t>((ficha.con_contrasena ? 1 : 0) | (ficha.solo_con_invitacion ? 2 : 0));
  const std::string pais = ficha.pais.empty() ? std::string(2, '\0') : ficha.pais;
  return a_mano(ficha, static_cast<std::uint8_t>(ficha.categoria), pais, acceso, static_cast<std::uint8_t>(ficha.nivel));
}

}

TEST_CASE("DirectorioTopesCoinciden") {
  CHECK(escrita(ficha_maxima()).size() == kFichaMaxima);
  CHECK(kFichaMaxima + 1 + kRelayDeFichaMaximo + 2 <= kMaximoBytesFicha);
}

TEST_CASE("FichaIdaYVuelta") {
  const Ficha ficha = ficha_comun();
  const Bytes bytes = escrita(ficha);
  CHECK(bytes == a_mano(ficha));
  CHECK(bytes[0] == 14);
  CHECK(bytes[1] == 0);
  Ficha leida;
  REQUIRE(se_lee(bytes, &leida));
  comparar(ficha, leida);
  CHECK(es_ficha_valida(ficha));
  Ficha sin_pais = ficha;
  sin_pais.pais.clear();
  sin_pais.etiquetas.clear();
  sin_pais.canales.clear();
  sin_pais.reglas.clear();
  sin_pais.descripcion.clear();
  sin_pais.ciudad.clear();
  Ficha otra;
  REQUIRE(se_lee(escrita(sin_pais), &otra));
  comparar(sin_pais, otra);
}

TEST_CASE("FichaConTopesJustosPasa") {
  const Ficha ficha = ficha_maxima();
  CHECK(es_ficha_valida(ficha));
  Ficha leida;
  REQUIRE(se_lee(escrita(ficha), &leida));
  comparar(ficha, leida);
}

TEST_CASE("FichaConUnaLetraDeMasNoPasa") {
  std::vector<Ficha> malas(6, ficha_comun());
  malas[0].nombre = std::string(33, 'a');
  malas[1].descripcion = std::string(141, 'a');
  malas[2].etiquetas = {std::string(17, 'a')};
  malas[3].ciudad = std::string(33, 'a');
  malas[4].reglas = std::string(301, 'a');
  malas[5].canales = {{std::string(33, 'a'), 1}};
  for (const Ficha& mala : malas) {
    CHECK_FALSE(es_ficha_valida(mala));
    CHECK(no_se_escribe(mala));
    CHECK_FALSE(se_lee(a_mano(mala)));
  }
  Ficha cuatro = ficha_comun();
  cuatro.etiquetas = {"a", "b", "c", "d"};
  CHECK_FALSE(es_ficha_valida(cuatro));
  CHECK(no_se_escribe(cuatro));
  CHECK_FALSE(se_lee(a_mano(cuatro)));
  Ficha vacia = ficha_comun();
  vacia.etiquetas = {""};
  CHECK(no_se_escribe(vacia));
  Ficha sin_nombre = ficha_comun();
  sin_nombre.nombre.clear();
  CHECK(no_se_escribe(sin_nombre));
}

TEST_CASE("FichaCategoriaFueraDeLista") {
  const Ficha ficha = ficha_comun();
  for (const std::uint8_t categoria : {std::uint8_t{0}, std::uint8_t{7}, std::uint8_t{255}}) {
    CHECK_FALSE(se_lee(a_mano(ficha, categoria, "AR", 1, 1)));
    Ficha mala = ficha;
    mala.categoria = static_cast<Categoria>(categoria);
    CHECK_FALSE(es_ficha_valida(mala));
    CHECK(no_se_escribe(mala));
  }
  CHECK(se_lee(a_mano(ficha, 6, "AR", 1, 1)));
}

TEST_CASE("FichaPaisConMinusculasNoPasa") {
  const Ficha ficha = ficha_comun();
  Ficha mala = ficha;
  mala.pais = "ar";
  CHECK_FALSE(es_ficha_valida(mala));
  CHECK(no_se_escribe(mala));
  CHECK_FALSE(se_lee(a_mano(ficha, 1, "ar", 1, 1)));
  CHECK_FALSE(se_lee(a_mano(ficha, 1, "Ar", 1, 1)));
  mala.pais = "A1";
  CHECK(no_se_escribe(mala));
}

TEST_CASE("FichaPaisDeUnaLetraNoPasa") {
  const Ficha ficha = ficha_comun();
  Ficha mala = ficha;
  for (const char* pais : {"A", "ARG", "\xC3\x91"}) {
    mala.pais = pais;
    CHECK_FALSE(es_ficha_valida(mala));
    CHECK(no_se_escribe(mala));
  }
  CHECK_FALSE(se_lee(a_mano(ficha, 1, std::string("A\0", 2), 1, 1)));
  CHECK_FALSE(se_lee(a_mano(ficha, 1, std::string("\0A", 2), 1, 1)));
  Ficha sin_pais;
  REQUIRE(se_lee(a_mano(ficha, 1, std::string(2, '\0'), 1, 1), &sin_pais));
  CHECK(sin_pais.pais.empty());
}

TEST_CASE("FichaAccesoConBitsDeMas") {
  const Ficha ficha = ficha_comun();
  CHECK(se_lee(a_mano(ficha, 1, "AR", 3, 1)));
  CHECK_FALSE(se_lee(a_mano(ficha, 1, "AR", 4, 1)));
  CHECK_FALSE(se_lee(a_mano(ficha, 1, "AR", 255, 1)));
  CHECK(se_lee(a_mano(ficha, 1, "AR", 0, 3)));
  CHECK_FALSE(se_lee(a_mano(ficha, 1, "AR", 0, 4)));
  Ficha mala = ficha;
  mala.nivel = static_cast<ventrik::Nivel>(4);
  CHECK_FALSE(es_ficha_valida(mala));
  CHECK(no_se_escribe(mala));
}

TEST_CASE("FichaDescripcionConSaltoNoPasa") {
  Ficha mala = ficha_comun();
  mala.descripcion = "una\nlinea";
  CHECK_FALSE(es_ficha_valida(mala));
  CHECK(no_se_escribe(mala));
  CHECK_FALSE(se_lee(a_mano(mala)));
  mala.descripcion = "con\ttab";
  CHECK(no_se_escribe(mala));
  Ficha reglas = ficha_comun();
  reglas.reglas = "una\nregla\notra";
  CHECK(es_ficha_valida(reglas));
  reglas.reglas = "\n\n";
  CHECK_FALSE(es_ficha_valida(reglas));
}

TEST_CASE("FichaVeinticincoCanalesNoPasa") {
  Ficha mala = ficha_comun();
  mala.canales.clear();
  for (std::size_t i = 0; i < 24; ++i) {
    mala.canales.push_back({"Canal " + std::to_string(i), 1});
  }
  CHECK(es_ficha_valida(mala));
  CHECK(se_lee(a_mano(mala)));
  mala.canales.push_back({"Canal 24", 1});
  CHECK_FALSE(es_ficha_valida(mala));
  CHECK(no_se_escribe(mala));
  CHECK_FALSE(se_lee(a_mano(mala)));
  Ficha doble_espacio = ficha_comun();
  doble_espacio.canales = {{"Dos  espacios", 0}};
  CHECK(no_se_escribe(doble_espacio));
}

TEST_CASE("FichaLecturaCortadaFalla") {
  const Bytes bytes = escrita(ficha_comun());
  for (std::size_t largo = 0; largo < bytes.size(); ++largo) {
    CHECK_FALSE(se_lee(Bytes(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(largo))));
  }
  Bytes de_mas = bytes;
  de_mas.push_back(0);
  CHECK_FALSE(se_lee(de_mas));
  Bytes sin_utf8 = bytes;
  sin_utf8[2] = 0xFF;
  CHECK_FALSE(se_lee(sin_utf8));
}
