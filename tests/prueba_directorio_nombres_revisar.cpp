#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "common/plegado.h"
#include "directory/base_directorio.h"
#include <doctest/doctest.h>

using ventrik::plegar;
using ventrik::directorio::BaseDirectorio;
using ventrik::directorio::kMsNombreConocido;
using ventrik::directorio::NombreConocido;
using ventrik::directorio::VeredictoDeNombre;

namespace {
constexpr std::uint64_t kAhora = 10 * kMsNombreConocido;
constexpr std::uint64_t kUnDia = 86400000;

ventrik::cifrado::Huella::Bytes huella(std::uint8_t marca) {
  ventrik::cifrado::Huella::Bytes bytes{};
  bytes[0] = marca;
  return bytes;
}

std::unique_ptr<BaseDirectorio> base_con(const std::string& nombre, std::uint8_t marca, std::uint64_t ahora) {
  auto base = BaseDirectorio::abrir(L"");
  REQUIRE(base);
  REQUIRE(base->anotar_nombres(std::vector<NombreConocido>{{nombre, huella(marca)}}, ahora));
  return base;
}
}

TEST_CASE("MismoNombreOtraHuellaImita") {
  auto base = base_con("Escuadron", 1, kAhora);
  CHECK(base->revisar_nombre("Escuadron", huella(2), kAhora + 1000) == VeredictoDeNombre::imita_a_otro);
  CHECK(base->revisar_nombre("escuadr\xC3\xB3n", huella(2), kAhora + 1000) == VeredictoDeNombre::imita_a_otro);
  CHECK(base->revisar_nombre("Escuadron", huella(1), kAhora + 1000) == VeredictoDeNombre::mismo);
  CHECK(base->revisar_nombre("Otro Nombre", huella(2), kAhora + 1000) == VeredictoDeNombre::libre);
}

TEST_CASE("ImitacionConOtroAlfabetoImita") {
  const std::string imitador = "\xD0\x95" "scuadron";
  REQUIRE(plegar(imitador).forma_de_letras == plegar("Escuadron").forma_de_letras);
  auto base = base_con("Escuadron", 1, kAhora);
  CHECK(base->revisar_nombre(imitador, huella(2), kAhora + 1000) == VeredictoDeNombre::imita_a_otro);
  CHECK(base->revisar_nombre("\xCE\x91" "lfa", huella(2), kAhora + 1000) == VeredictoDeNombre::libre);
  auto griego = base_con("Alfa", 1, kAhora);
  CHECK(griego->revisar_nombre("\xCE\x91" "lfa", huella(2), kAhora + 1000) == VeredictoDeNombre::imita_a_otro);
}

TEST_CASE("ImitacionNoBloqueaAlOriginal") {
  const std::string imitador = "\xD0\x95" "scuadron";
  REQUIRE(plegar(imitador).forma_de_letras == plegar("Escuadron").forma_de_letras);
  REQUIRE(ventrik::mezcla_alfabetos(plegar(imitador).base));
  auto base = base_con(imitador, 2, kAhora);
  CHECK(base->revisar_nombre("Escuadron", huella(1), kAhora + 1000) == VeredictoDeNombre::gana_al_imitador);
  CHECK(base->revisar_nombre(imitador, huella(2), kAhora + 1000) == VeredictoDeNombre::mismo);
  CHECK(base->revisar_nombre(imitador, huella(3), kAhora + 1000) == VeredictoDeNombre::imita_a_otro);
}

TEST_CASE("NombreCirilicoNoLoDesplazaUnoLatino") {
  const std::string cirilico = "\xD0\xA1\xD0\x90\xD0\x9C";
  REQUIRE(plegar(cirilico).forma_de_letras == plegar("CAM").forma_de_letras);
  REQUIRE_FALSE(ventrik::mezcla_alfabetos(plegar(cirilico).base));
  auto base = base_con(cirilico, 1, kAhora);
  CHECK(base->revisar_nombre("CAM", huella(2), kAhora + 1000) == VeredictoDeNombre::imita_a_otro);
  CHECK(base->revisar_nombre(cirilico, huella(1), kAhora + 1000) == VeredictoDeNombre::mismo);
}

TEST_CASE("NombreDeOtraHuellaSoloPorNumerosPasa") {
  REQUIRE_FALSE(plegar("Sala de Brun0").forma_de_letras == plegar("Sala de Bruno").forma_de_letras);
  auto base = base_con("Sala de Bruno", 1, kAhora);
  CHECK(base->revisar_nombre("Sala de Brun0", huella(2), kAhora + 1000) == VeredictoDeNombre::libre);
}

TEST_CASE("FormaVaciaEsLibre") {
  REQUIRE(plegar("-- !!").forma_de_letras.empty());
  auto base = base_con("Escuadron", 1, kAhora);
  CHECK(base->revisar_nombre("-- !!", huella(2), kAhora + 1000) == VeredictoDeNombre::libre);
  CHECK(base->revisar_nombre("", huella(2), kAhora + 1000) == VeredictoDeNombre::libre);
}

TEST_CASE("NombreViejoDeTreintaDiasEsLibre") {
  auto base = base_con("Escuadron", 1, kAhora);
  CHECK(base->revisar_nombre("Escuadron", huella(2), kAhora + kUnDia) == VeredictoDeNombre::imita_a_otro);
  CHECK(base->revisar_nombre("Escuadron", huella(2), kAhora + kMsNombreConocido + 1) == VeredictoDeNombre::libre);
  CHECK(base->revisar_nombre("Escuadron", huella(1), kAhora + 40 * kUnDia) == VeredictoDeNombre::mismo);
}
