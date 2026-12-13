#include "client/reportes.h"

#include <cstddef>
#include <string>
#include <string_view>

namespace ventrik::cliente {
namespace {

constexpr std::string_view kEsquema = "ventrik://";

bool es_espacio(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

bool es_enlace(std::string_view texto, std::size_t pos) {
  return texto.compare(pos, kEsquema.size(), kEsquema) == 0;
}

std::size_t fin_de_palabra(std::string_view texto, std::size_t pos) {
  while (pos < texto.size() && !es_espacio(texto[pos])) ++pos;
  return pos;
}

bool es_correo(std::string_view palabra) {
  const std::size_t arroba = palabra.find('@');
  if (arroba == std::string_view::npos) return false;
  return palabra.find('.', arroba + 1) != std::string_view::npos;
}

bool es_cifra(char c) {
  return c >= '0' && c <= '9';
}

bool coincidir_ipv4(std::string_view texto, std::size_t inicio, std::size_t& fin) {
  if (inicio > 0 && es_cifra(texto[inicio - 1])) return false;
  fin = inicio;
  for (std::size_t grupo = 0; grupo < 4; ++grupo) {
    std::size_t digitos = 0;
    while (digitos < 3 && fin < texto.size() && es_cifra(texto[fin])) {
      ++digitos;
      ++fin;
    }
    if (digitos == 0) return false;
    if (grupo < 3) {
      if (fin >= texto.size() || texto[fin] != '.') return false;
      ++fin;
    }
  }
  if (fin < texto.size() && es_cifra(texto[fin])) return false;
  return true;
}

}

std::string tapar_enlaces_y_correos(std::string_view texto) {
  std::string paso;
  paso.reserve(texto.size());
  std::size_t i = 0;
  while (i < texto.size()) {
    if (es_enlace(texto, i)) {
      paso += "***";
      i = fin_de_palabra(texto, i);
    } else {
      paso.push_back(texto[i]);
      ++i;
    }
  }

  std::string salida;
  salida.reserve(paso.size());
  i = 0;
  while (i < paso.size()) {
    if (es_espacio(paso[i])) {
      salida.push_back(paso[i]);
      ++i;
    } else {
      std::size_t fin = i;
      while (fin < paso.size() && !es_espacio(paso[fin])) ++fin;
      const std::string_view palabra = std::string_view(paso).substr(i, fin - i);
      if (es_correo(palabra)) {
        salida += "***";
      } else {
        salida.append(palabra);
      }
      i = fin;
    }
  }
  return salida;
}

std::string tapar_ipv4(std::string_view texto) {
  std::string salida;
  salida.reserve(texto.size());
  std::size_t i = 0;
  while (i < texto.size()) {
    std::size_t fin = 0;
    if (es_cifra(texto[i]) && coincidir_ipv4(texto, i, fin)) {
      salida += "***";
      i = fin;
    } else {
      salida.push_back(texto[i]);
      ++i;
    }
  }
  return salida;
}

}
