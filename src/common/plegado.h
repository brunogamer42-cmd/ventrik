#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
namespace ventrik {
constexpr std::size_t kMaximoBytesPlegado = 1024;
struct Plegado {
  std::wstring busqueda;
  std::wstring base;
  std::wstring forma_de_letras;
  std::wstring forma;
};
enum class Parecido : std::uint8_t { distintos, iguales, imitacion, se_parece };
Plegado plegar(std::string_view texto);
Parecido parecido(const Plegado& uno, const Plegado& otro);
bool es_nombre_de_fabrica(std::string_view nombre);
bool mezcla_alfabetos(std::wstring_view texto);
bool cero_disfrazado(std::wstring_view base);
}
