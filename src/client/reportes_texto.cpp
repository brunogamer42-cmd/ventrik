#include "client/reportes.h"
#include "common/texto.h"
#include "common/textos.h"
#include "common/utf.h"

#include <cstddef>
#include <string>
#include <string_view>

namespace ventrik::cliente {
namespace {

std::size_t largo_del_caracter(unsigned char primero) {
  if ((primero & 0x80) == 0) return 1;
  if ((primero & 0xE0) == 0xC0 && primero >= 0xC2) return 2;
  if ((primero & 0xF0) == 0xE0) return 3;
  if ((primero & 0xF8) == 0xF0 && primero <= 0xF4) return 4;
  return 0;
}

bool es_continuacion(unsigned char byte) {
  return (byte & 0xC0) == 0x80;
}

std::string recortar(std::string_view entrada) {
  const std::size_t primero = entrada.find_first_not_of(" \n");
  if (primero == std::string_view::npos) return {};
  const std::size_t ultimo = entrada.find_last_not_of(" \n");
  return std::string(entrada.substr(primero, ultimo - primero + 1));
}

std::string cortar_a(std::string_view entrada, std::size_t maximo) {
  if (maximo == 0) return {};
  std::string salida;
  std::size_t i = 0;
  while (i < entrada.size()) {
    const std::size_t longitud = largo_del_caracter(static_cast<unsigned char>(entrada[i]));
    if (longitud == 0 || i + longitud > entrada.size()) break;
    if (i + longitud > maximo) break;
    salida.append(entrada.data() + i, longitud);
    i += longitud;
  }
  return salida;
}

std::string_view frecuencia_texto(Idioma idioma, Frecuencia frecuencia) {
  Clave clave = Clave::reportar_frecuencia_a_veces;
  switch (frecuencia) {
    case Frecuencia::siempre:
      clave = Clave::reportar_frecuencia_siempre;
      break;
    case Frecuencia::a_veces:
      clave = Clave::reportar_frecuencia_a_veces;
      break;
    case Frecuencia::una_vez:
      clave = Clave::reportar_frecuencia_una_vez;
      break;
  }
  return texto(idioma, clave);
}

}

std::string sacar_invisibles(std::string_view entrada, bool con_saltos, std::size_t maximo) {
  if (maximo == 0) return {};
  std::string limpio;
  limpio.reserve(entrada.size());
  const unsigned char salto = static_cast<unsigned char>('\n');
  std::size_t i = 0;
  while (i < entrada.size()) {
    const unsigned char primero = static_cast<unsigned char>(entrada[i]);
    const std::size_t longitud = largo_del_caracter(primero);
    if (longitud == 0 || i + longitud > entrada.size()) {
      ++i;
      continue;
    }
    bool valido = true;
    for (std::size_t j = 1; j < longitud; ++j) {
      if (!es_continuacion(static_cast<unsigned char>(entrada[i + j]))) {
        valido = false;
        break;
      }
    }
    if (!valido || !es_utf8_valido(std::string_view(entrada.data() + i, longitud))) {
      ++i;
      continue;
    }
    const std::string_view caracter(entrada.data() + i, longitud);
    if ((con_saltos && primero == salto) || solo_caracteres_visibles(caracter)) {
      limpio.append(caracter.data(), caracter.size());
    }
    i += longitud;
  }
  return recortar(cortar_a(recortar(limpio), maximo));
}

std::string texto_del_reporte(const FormularioDeReporte& formulario, Idioma idioma) {
  std::string resultado = sacar_invisibles(formulario.que_paso, true, kMaximoQuePaso);
  if (resultado.empty()) return {};
  if (formulario.tipo == protocolo::TipoDeReporte::algo_anda_mal) {
    const std::string haciendo = sacar_invisibles(formulario.haciendo, false, kMaximoHaciendo);
    if (!haciendo.empty()) {
      resultado += "\n\n";
      resultado += texto(idioma, Clave::reportar_texto_haciendo);
      resultado += " ";
      resultado += haciendo;
    }
  }
  resultado += "\n";
  resultado += texto(idioma, Clave::reportar_texto_frecuencia);
  resultado += " ";
  resultado += frecuencia_texto(idioma, formulario.frecuencia);
  return resultado;
}

}
