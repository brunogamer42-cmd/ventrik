#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "common/plegado.h"
#include "directory/base_directorio.h"
#include <doctest/doctest.h>

using ventrik::Parecido;
using ventrik::parecido;
using ventrik::plegar;
using ventrik::directorio::BaseDirectorio;
using ventrik::directorio::kMsNombreConocido;
using ventrik::directorio::NombreConocido;
using ventrik::directorio::VeredictoDeNombre;

namespace {
constexpr std::uint64_t kAhora = 10 * kMsNombreConocido;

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

Parecido entre(const std::string& uno, const std::string& otro) { return parecido(plegar(uno), plegar(otro)); }
}

TEST_CASE("CeroPorOEsImitacion") {
  REQUIRE(plegar("Sala de Brun0").forma_de_letras == plegar("Sala de Bruno").forma_de_letras);
  auto base = base_con("Sala de Bruno", 1, kAhora);
  CHECK(base->revisar_nombre("Sala de Brun0", huella(2), kAhora + 1000) == VeredictoDeNombre::imita_a_otro);
  CHECK(base->revisar_nombre("Sala de Bruno", huella(1), kAhora + 1000) == VeredictoDeNombre::mismo);
}

TEST_CASE("LaOLetraLeGanaAlCero") {
  auto base = base_con("Sala de Brun0", 1, kAhora);
  CHECK(base->revisar_nombre("Sala de Bruno", huella(2), kAhora + 1000) == VeredictoDeNombre::gana_al_imitador);
}

TEST_CASE("NumeroConCerosNoSeLoGanaLaO") {
  auto base = base_con("Clan 2000", 1, kAhora);
  CHECK(base->revisar_nombre("Clan 2OOO", huella(2), kAhora + 1000) == VeredictoDeNombre::imita_a_otro);
  auto otra = base_con("Sala 10", 1, kAhora);
  CHECK(otra->revisar_nombre("Sala 1O", huella(2), kAhora + 1000) == VeredictoDeNombre::imita_a_otro);
}

TEST_CASE("OtrosNumerosPorLetrasSiguenPasando") {
  REQUIRE_FALSE(plegar("Sala de Brun8").forma_de_letras == plegar("Sala de BrunB").forma_de_letras);
  auto base = base_con("Sala de BrunB", 1, kAhora);
  CHECK(base->revisar_nombre("Sala de Brun8", huella(2), kAhora + 1000) == VeredictoDeNombre::libre);
  auto sala = base_con("Sala Oficial", 1, kAhora);
  CHECK(sala->revisar_nombre("Sala Oficia1", huella(2), kAhora + 1000) == VeredictoDeNombre::libre);
}

TEST_CASE("LaOLetraSeQuedaConLaFilaDelCero") {
  auto base = base_con("Sala de Brun0", 1, kAhora);
  REQUIRE(base->anotar_nombres(std::vector<NombreConocido>{{"Sala de Bruno", huella(2)}}, kAhora + 1000));
  CHECK(base->revisar_nombre("Sala de Brun0", huella(1), kAhora + 2000) == VeredictoDeNombre::imita_a_otro);
  CHECK(base->revisar_nombre("Sala de Bruno", huella(2), kAhora + 2000) == VeredictoDeNombre::mismo);
}

TEST_CASE("CeroSueltoNoLeGanaAlNumeroConCeros") {
  auto base = base_con("Clan 2000", 1, kAhora);
  REQUIRE(base->anotar_nombres(std::vector<NombreConocido>{{"Clan 2OOO", huella(2)}}, kAhora + 1000));
  CHECK(base->revisar_nombre("Clan 2000", huella(1), kAhora + 2000) == VeredictoDeNombre::mismo);
  CHECK(base->revisar_nombre("Clan 2OOO", huella(2), kAhora + 2000) == VeredictoDeNombre::imita_a_otro);
}

TEST_CASE("CeroMatematicoEsImitacion") {
  const std::string con_cero = "Sala \xF0\x9D\x9F\x8E" "ficial";
  REQUIRE(plegar(con_cero).forma_de_letras == plegar("Sala Oficial").forma_de_letras);
  CHECK(entre(con_cero, "Sala Oficial") == Parecido::imitacion);
  const std::string con_uno = "Sala \xF0\x9D\x9F\x8F" "ficial";
  CHECK(plegar(con_uno).forma_de_letras == plegar("Sala 1ficial").forma_de_letras);
  CHECK_FALSE(plegar(con_uno).forma_de_letras == plegar("Sala Oficial").forma_de_letras);
  auto base = base_con("Sala Oficial", 1, kAhora);
  CHECK(base->revisar_nombre(con_cero, huella(2), kAhora + 1000) == VeredictoDeNombre::imita_a_otro);
}
