#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include <gsl/gsl>
#include <mbedtls/sha256.h>

#include "common/cifrado/secreto.h"

namespace ventrik {
class SumaSha256 {
 public:
  SumaSha256();
  ~SumaSha256();
  SumaSha256(const SumaSha256&) = delete;
  SumaSha256& operator=(const SumaSha256&) = delete;

  void sumar(gsl::span<const std::uint8_t> datos);
  std::array<std::uint8_t, 32> terminar();
  void reiniciar();

 private:
  mbedtls_sha256_context contexto_;
};

bool leer_tramo(void* archivo, std::uint64_t desde, gsl::span<std::uint8_t> destino);

bool escribir_tramo(void* archivo, std::uint64_t desde, gsl::span<const std::uint8_t> datos);

std::optional<std::uint64_t> largo_de(void* archivo);

bool cortar_en(void* archivo, std::uint64_t largo);


enum class LecturaArchivo { leido, no_existe, demasiado_grande, error };

LecturaArchivo leer_archivo(const std::wstring& ruta, std::size_t maximo,
                            cifrado::Secreto& contenido);

bool escribir_archivo_completo(const std::wstring& ruta, gsl::span<const std::uint8_t> contenido,
                               const std::function<bool()>& cortar = {});

enum class EscrituraNueva { escrito, ya_existe, error };

EscrituraNueva escribir_archivo_nuevo(const std::wstring& ruta,
                                      gsl::span<const std::uint8_t> contenido);

void borrar_temporales_de(const std::wstring& ruta);

bool borrar_con_ceros(const std::wstring& ruta);

bool crear_carpetas(const std::wstring& ruta);

std::wstring carpeta_de_datos(const std::wstring& nombre);

std::wstring ruta_completa(const std::wstring& ruta);

class Candado {
 public:
  explicit Candado(const std::wstring& ruta);
  ~Candado();
  Candado(const Candado&) = delete;
  Candado& operator=(const Candado&) = delete;

  bool tomado() const;

 private:
  void* manija_;
};

}
