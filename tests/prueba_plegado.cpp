#include <string>
#include <utility>
#include <vector>

#include "common/plegado.h"
#include <doctest/doctest.h>

using namespace ventrik;

namespace {

Parecido entre(const std::string& uno, const std::string& otro) {
  return parecido(plegar(uno), plegar(otro));
}

bool bloquea(Parecido p) { return p == Parecido::iguales || p == Parecido::imitacion; }

}

TEST_CASE("PlegadoSinMayusculasNiTildes") {
  const Plegado p = plegar("Escuadr\xC3\xB3n");
  CHECK(p.busqueda == L"ESCUADRON");
  CHECK(p.base == L"ESCUADRON");
  CHECK(p.forma == L"ESCUADRON");
  CHECK(entre("escuadron", "Escuadr\xC3\xB3n") == Parecido::iguales);
  CHECK(entre("ESCUADR\xC3\x93N", "escuadron") == Parecido::iguales);
  CHECK(entre("Mi-Escuadr\xC3\xB3n!", "mi escuadron") == Parecido::iguales);
}

TEST_CASE("PlegadoMarcaImitacionCirilica") {
  CHECK(entre("\xD0\x95" "scuadr\xC3\xB3n", "Escuadr\xC3\xB3n") == Parecido::imitacion);
  CHECK(entre("\xD0\xB5" "scuadron", "Escuadron") == Parecido::imitacion);
  CHECK(entre("\xD0\xA1" "ala de Bruno", "Cala de Bruno") == Parecido::imitacion);
  CHECK(entre("Escuadr\xC3\xB3n", "\xD0\x95" "scuadr\xC3\xB3n") == Parecido::imitacion);
}

TEST_CASE("PlegadoMarcaImitacionGriega") {
  CHECK(entre("\xCE\x91" "lfa", "Alfa") == Parecido::imitacion);
  CHECK(entre("\xCE\xB1" "lfa", "Alfa") == Parecido::imitacion);
  CHECK(entre("\xCE\x9F" "ro", "Oro") == Parecido::imitacion);
}

TEST_CASE("PlegadoLetrasDoblesSonImitacion") {
  const Parecido doble = entre("\xE2\x84\x82" "lan", "Clan");
  CHECK(bloquea(doble));
  const Parecido gotica = entre("\xE2\x84\x8D" "ola", "Hola");
  CHECK(bloquea(gotica));
}

TEST_CASE("PlegadoLetrasMatematicasSonImitacion") {
  const Parecido negrita = entre("\xF0\x9D\x90\x92" "ala", "Sala");
  CHECK(bloquea(negrita));
  const Parecido numero = entre("Sala \xF0\x9D\x9F\x8E", "Sala 0");
  CHECK(bloquea(numero));
  CHECK(plegar("\xF0\x9D\x90\x92").forma_de_letras == L"S");
}

TEST_CASE("PlegadoNumerosPorLetrasSeParecen") {
  CHECK(entre("Sala de Brun0", "Sala de Bruno") == Parecido::imitacion);
  CHECK(entre("Sala de Brun8", "Sala de BrunB") == Parecido::se_parece);
  CHECK(entre("B4SE", "Base") == Parecido::se_parece);
  CHECK(entre("T3AM", "Team") == Parecido::se_parece);
}

TEST_CASE("PlegadoTeam5YTeamsSeParecenSinSerImitacion") {
  CHECK(entre("Team 5", "Teams") == Parecido::se_parece);
  CHECK(entre("Teams", "Team 5") == Parecido::se_parece);
  CHECK(entre("Team 5", "Teams") != Parecido::imitacion);
}

TEST_CASE("PlegadoClanYCianSonImitacion") {
  CHECK(entre("Clan", "Cian") == Parecido::imitacion);
  CHECK(entre("CIAN", "clan") == Parecido::imitacion);
}

TEST_CASE("PlegadoAnchoCompletoSonIguales") {
  CHECK(entre("\xEF\xBC\xA2\xEF\xBC\xB2\xEF\xBC\xB5\xEF\xBC\xAE\xEF\xBC\xAF", "Bruno") == Parecido::iguales);
  CHECK(entre("Bruno", "\xEF\xBC\xA2\xEF\xBC\xB2\xEF\xBC\xB5\xEF\xBC\xAE\xEF\xBC\xAF") == Parecido::iguales);
}

TEST_CASE("PlegadoSinLetrasNuncaEsIgual") {
  CHECK(entre("\xE2\x98\x85\xE2\x98\x85\xE2\x98\x85", "\xE2\x99\xA6\xE2\x99\xA6") == Parecido::distintos);
  CHECK(entre("\xE2\x98\x85\xE2\x98\x85\xE2\x98\x85", "\xE2\x98\x85\xE2\x98\x85\xE2\x98\x85") == Parecido::distintos);
  CHECK(entre("!!!", "...") == Parecido::distintos);
  CHECK(entre("", "") == Parecido::distintos);
  CHECK(plegar("\xE2\x98\x85\xE2\x98\x85").forma.empty());
}

TEST_CASE("PlegadoTextoInvalidoQuedaVacio") {
  for (const std::string& texto :
       {std::string(), std::string("\xFF\xFE"), std::string("a\xC3"), std::string("\xED\xA0\x80"),
        std::string(kMaximoBytesPlegado + 1, 'a')}) {
    const Plegado p = plegar(texto);
    CHECK(p.busqueda.empty());
    CHECK(p.base.empty());
    CHECK(p.forma_de_letras.empty());
    CHECK(p.forma.empty());
  }
  CHECK_FALSE(plegar(std::string(kMaximoBytesPlegado, 'a')).forma.empty());
}

TEST_CASE("PlegadoBusquedaJuntaEspacios") {
  CHECK(plegar("  Hola   Mundo  ").busqueda == L"HOLA MUNDO");
  CHECK(plegar("Hola Mundo").busqueda == L"HOLA MUNDO");
  CHECK(plegar("Hola Mundo").base == L"HOLAMUNDO");
  CHECK(plegar("Caf\xC3\xA9  del   Sur").busqueda == L"CAFE DEL SUR");
}

TEST_CASE("PlegadoDistintosDeVerdad") {
  CHECK(entre("Escuadr\xC3\xB3n 1", "Escuadr\xC3\xB3n 2") == Parecido::distintos);
  CHECK(entre("Bruno", "Brunos") == Parecido::distintos);
  CHECK(entre("Sala de Bruno", "Sala de Ana") == Parecido::distintos);
}

TEST_CASE("PlegadoTamanosDeLasFormas") {
  for (const std::string& texto : {std::string("Hola 0 L"), std::string("\xF0\x9D\x90\x92" "ala"),
                                   std::string("\xD0\x95" "scuadr\xC3\xB3n"), std::string("\xF0\x9F\x98\x80 x")}) {
    const Plegado p = plegar(texto);
    CHECK(p.forma.size() == p.forma_de_letras.size());
    CHECK(p.forma_de_letras.size() <= p.base.size());
    CHECK(parecido(p, p) == Parecido::iguales);
  }
}

TEST_CASE("PlegadoMinusculasParecidas") {
  const std::vector<std::pair<std::string, std::string>> casos = {
      {"Bru\xCE\xB7" "o", "Bruno"},   {"Ni\xCE\xBD" "el", "Nivel"},   {"Br\xCF\x85" "no", "Bruno"},
      {"\xCF\x89" "olf", "Wolf"},      {"B\xD0\xB3" "uno", "Bruno"},   {"\xD1\x8C" "runo", "Bruno"},
      {"Bru\xD0\xBF" "o", "Bruno"},   {"\xD4\x81" "ado", "Dado"},     {"Brun\xD6\x85", "Bruno"},
      {"Bru\xD5\xB8" "o", "Bruno"},   {"Br\xD5\xBD" "no", "Bruno"}};
  for (const auto& caso : casos) {
    const Plegado imitado = plegar(caso.first);
    CHECK_FALSE(imitado.forma.empty());
    CHECK(imitado.forma == plegar(caso.second).forma);
    CHECK(bloquea(entre(caso.first, caso.second)));
  }
  CHECK(plegar("Bru\xCE\xB7" "o").forma == L"BRUNO");
  CHECK(entre("Bruno", "Bruna") == Parecido::distintos);
  CHECK(entre("\xCE\x97" "ola", "Hola") == Parecido::imitacion);
}

TEST_CASE("PlegadoElePorIEsImitacion") {
  CHECK(entre("Sala Oflcial", "Sala Oficial") == Parecido::imitacion);
  CHECK(entre("Sala Oficia1", "Sala Oficial") == Parecido::se_parece);
}
