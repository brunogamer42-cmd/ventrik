#include "client/reportes.h"
#include <cstddef>
#include <string>
#include <string_view>

namespace ventrik::cliente {
namespace {

bool es_cifra(char c) {
  const unsigned char u = static_cast<unsigned char>(c);
  return u >= '0' && u <= '9';
}

bool es_letra_hex(char c) {
  const unsigned char u = static_cast<unsigned char>(c);
  return (u >= 'a' && u <= 'f') || (u >= 'A' && u <= 'F');
}

bool es_hex(char c) {
  return es_cifra(c) || es_letra_hex(c);
}

bool es_zona(char c) {
  const unsigned char u = static_cast<unsigned char>(c);
  return (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || es_cifra(c);
}

bool es_ipv6(std::string_view tira) {
  std::size_t dos_puntos = 0;
  bool letra = false;
  for (const char c : tira) {
    if (c == ':') {
      ++dos_puntos;
    } else if (es_letra_hex(c)) {
      letra = true;
    }
  }
  if (dos_puntos < 2) return false;
  if (tira.find("::") != std::string_view::npos) return true;
  return letra || dos_puntos >= 5;
}

}

std::string tapar_ipv6(std::string_view texto) {
  std::string resultado;
  resultado.reserve(texto.size());
  std::size_t i = 0;
  const std::size_t n = texto.size();
  while (i < n) {
    const char c = texto[i];
    if (!es_hex(c) && c != ':') {
      resultado.push_back(c);
      ++i;
      continue;
    }
    std::size_t fin = i;
    while (fin < n && (es_hex(texto[fin]) || texto[fin] == ':')) ++fin;
    if (!es_ipv6(texto.substr(i, fin - i))) {
      resultado.append(texto.substr(i, fin - i));
      i = fin;
      continue;
    }
    std::size_t fin_total = fin;
    if (fin_total + 1 < n && texto[fin_total] == '%' && es_zona(texto[fin_total + 1])) {
      fin_total += 2;
      while (fin_total < n && es_zona(texto[fin_total])) ++fin_total;
    }
    if (i > 0 && texto[i - 1] == '[' && fin_total < n && texto[fin_total] == ']') {
      ++fin_total;
      if (!resultado.empty() && resultado.back() == '[') {
        resultado.pop_back();
      }
    }
    resultado.append("***");
    i = fin_total;
  }
  return resultado;
}

}
