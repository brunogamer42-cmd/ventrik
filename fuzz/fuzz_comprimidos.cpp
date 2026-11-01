#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "client/comprimidos.h"
#include "common/tipos_de_archivo.h"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t largo) {
  std::string_view texto;
  if (largo > 0) {
    texto = std::string_view(reinterpret_cast<const char*>(datos), largo);
  }
  const bool valida = ventrik::cliente::es_contrasena_valida(texto);
  std::uint64_t total = static_cast<std::uint64_t>(valida ? 1 : 0);
  const auto lista = ventrik::cliente::leer_lista_de_7zip(texto);
  if (lista.has_value()) {
    total += lista->archivos;
    total += lista->bytes;
    for (const auto& entrada : lista->entradas) {
      total += entrada.tamano;
      total += static_cast<std::uint64_t>(entrada.ruta.size());
      total += static_cast<std::uint64_t>(entrada.carpeta ? 1 : 0);
      total += static_cast<std::uint64_t>(entrada.cifrada ? 1 : 0);
    }
  }
  const gsl::span<const std::uint8_t> todo(datos, largo);
  const auto cabecera = todo.first(std::min(largo, ventrik::tipos::kBytesParaReconocer));
  const ventrik::tipos::Reconocido reconocido = ventrik::tipos::reconocer(cabecera);
  total += static_cast<std::uint64_t>(reconocido.real) + static_cast<std::uint64_t>(reconocido.tipo);
  for (const ventrik::tipos::Real real : {ventrik::tipos::Real::zip, ventrik::tipos::Real::rar4, ventrik::tipos::Real::rar5,
                                          ventrik::tipos::Real::siete_z, reconocido.real}) {
    total += static_cast<std::uint64_t>(ventrik::tipos::contrasena_por_cabecera(real, cabecera));
    total += static_cast<std::uint64_t>(ventrik::tipos::contrasena_por_cabecera(real, todo));
  }
  if (total == 0x123456789ull) {
    return 1;
  }
  return 0;
}
