#include <initializer_list>
#include <string>

#include "common/plegado.h"
#include <doctest/doctest.h>

using namespace ventrik;

namespace {
std::wstring letras(std::initializer_list<unsigned> codigos) {
  std::wstring texto;
  for (const unsigned codigo : codigos) {
    texto.push_back(static_cast<wchar_t>(codigo));
  }
  return texto;
}

const std::wstring kCirilico = letras({0x041F, 0x0440, 0x0438, 0x0432, 0x0435, 0x0442});
const std::wstring kGriego = letras({0x0391, 0x03BB, 0x03C6, 0x03B1});
}

TEST_CASE("MezclaLatinYCirilico") {
  CHECK(mezcla_alfabetos(letras({0x0435}) + L"SCUADRON"));
  CHECK(mezcla_alfabetos(L"ESCUADRON" + letras({0x0441})));
  CHECK(mezcla_alfabetos(L"ESCUADR" + letras({0x00D3}) + L"N" + letras({0x0435})));
  CHECK(mezcla_alfabetos(letras({0x0391}) + L"LFA"));
  CHECK(mezcla_alfabetos(kGriego + kCirilico));
  CHECK(mezcla_alfabetos(L"Sala " + kCirilico));
  CHECK(mezcla_alfabetos(plegar("\xD0\x95" "scuadron").base));
  CHECK(mezcla_alfabetos(plegar("\xCE\x91" "lfa").base));
}

TEST_CASE("SoloCirilicoNoMezcla") {
  CHECK_FALSE(mezcla_alfabetos(kCirilico));
  CHECK_FALSE(mezcla_alfabetos(kCirilico + L" 123 - " + kCirilico));
  CHECK_FALSE(mezcla_alfabetos(plegar("\xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82").base));
  CHECK_FALSE(mezcla_alfabetos(kGriego));
}

TEST_CASE("SoloLatinNoMezcla") {
  CHECK_FALSE(mezcla_alfabetos(L"ESCUADRON"));
  CHECK_FALSE(mezcla_alfabetos(L"escuadron 123"));
  CHECK_FALSE(mezcla_alfabetos(L"ESCUADR" + letras({0x00D3}) + L"N"));
  CHECK_FALSE(mezcla_alfabetos(plegar("Escuadr\xC3\xB3n").base));
}

TEST_CASE("SinLetrasNoMezcla") {
  CHECK_FALSE(mezcla_alfabetos(L""));
  CHECK_FALSE(mezcla_alfabetos(L"1234 -_!"));
  CHECK_FALSE(mezcla_alfabetos(plegar("12 34").base));
}
