#include <ostream>
#include <string>

#include <doctest/doctest.h>

#include "client/reportes.h"
#include "common/texto.h"
#include "common/utf.h"

using ventrik::Clave;
using ventrik::cliente::Frecuencia;
using ventrik::cliente::FormularioDeReporte;
using ventrik::cliente::sacar_invisibles;
using ventrik::cliente::texto_del_reporte;
using ventrik::protocolo::TipoDeReporte;

namespace {
FormularioDeReporte formulario_de(const std::string& que_paso) {
  FormularioDeReporte formulario;
  formulario.que_paso = que_paso;
  return formulario;
}

std::string texto_de(ventrik::Idioma idioma, Clave clave) { return std::string(ventrik::texto(idioma, clave)); }
}

TEST_CASE("InvisiblesYDireccionSeSacan") {
  CHECK(sacar_invisibles("a\xE2\x80\x8B" "b\xEF\xB8\x8F" "c", false, 100) == "abc");
  CHECK(sacar_invisibles("a\xE2\x80\xAE" "b\xE2\x80\x8F" "c", false, 100) == "abc");
  CHECK(sacar_invisibles("a\r\nb\tc\x7F" "d", false, 100) == "abcd");
  CHECK(sacar_invisibles("a\r\nb\tc", true, 100) == "a\nbc");
  CHECK(sacar_invisibles("  hola  mundo \n ", true, 100) == "hola  mundo");
  CHECK(sacar_invisibles("a\x80" "b\xC3" "c", false, 100) == "abc");
  CHECK(sacar_invisibles("", true, 100).empty());
  CHECK(sacar_invisibles("abc", true, 0).empty());
  const std::string raro = sacar_invisibles(std::string("x\xE2\x80\xAE") + "y", true, 100);
  CHECK(ventrik::solo_caracteres_visibles(raro));
}

TEST_CASE("CorteSinPartirLetras") {
  CHECK(sacar_invisibles("ab\xC3\xB1", false, 3) == "ab");
  CHECK(sacar_invisibles("ab\xC3\xB1", false, 4) == "ab\xC3\xB1");
  CHECK(sacar_invisibles("\xE2\x82\xAC", false, 2).empty());
  CHECK(sacar_invisibles("abc def", false, 4) == "abc");
  const std::string largo = std::string(ventrik::cliente::kMaximoQuePaso - 1, 'a') + "\xC3\xB1" + "zzz";
  const std::string corto = sacar_invisibles(largo, true, ventrik::cliente::kMaximoQuePaso);
  CHECK(corto.size() == ventrik::cliente::kMaximoQuePaso - 1);
  CHECK(ventrik::es_utf8_valido(corto));
  const std::string justo = sacar_invisibles(std::string(ventrik::cliente::kMaximoQuePaso + 5, 'b'), true,
                                             ventrik::cliente::kMaximoQuePaso);
  CHECK(justo.size() == ventrik::cliente::kMaximoQuePaso);
}

TEST_CASE("TextoDelReporteLlevaHaciendoYFrecuencia") {
  const auto es = ventrik::elegir_idioma("es");
  FormularioDeReporte formulario = formulario_de("Se corta");
  formulario.haciendo = "Hablando";
  formulario.frecuencia = Frecuencia::siempre;
  CHECK(texto_del_reporte(formulario, es) ==
        "Se corta\n\n" + texto_de(es, Clave::reportar_texto_haciendo) + " Hablando\n" +
            texto_de(es, Clave::reportar_texto_frecuencia) + " " + texto_de(es, Clave::reportar_frecuencia_siempre));
  formulario.tipo = TipoDeReporte::tengo_una_idea;
  formulario.frecuencia = Frecuencia::una_vez;
  CHECK(texto_del_reporte(formulario, es) == "Se corta\n" + texto_de(es, Clave::reportar_texto_frecuencia) + " " +
                                                texto_de(es, Clave::reportar_frecuencia_una_vez));
  formulario.tipo = TipoDeReporte::algo_anda_mal;
  formulario.haciendo = "  \xE2\x80\x8B ";
  formulario.frecuencia = Frecuencia::a_veces;
  CHECK(texto_del_reporte(formulario, es) == "Se corta\n" + texto_de(es, Clave::reportar_texto_frecuencia) + " " +
                                                texto_de(es, Clave::reportar_frecuencia_a_veces));
}

TEST_CASE("Utf8InvalidoSeSaca") {
  CHECK(sacar_invisibles("a\xED\xB8\xB8" "b\xF4\xB7\xB7\xB7" "c\xE0\x80\x80" "d", false, 100) == "abcd");
}
