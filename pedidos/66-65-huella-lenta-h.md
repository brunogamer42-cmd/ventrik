# Pedido 66-65: `src/common/protocol/huella_lenta.h`, búsqueda y clave del código corto

Archivo que ya existe: devolvelo entero, con solo estos cambios. No toques nada más (la función `huella_lenta` de dos argumentos queda como está; se borra en otro pedido).

1. Agregá `#include "common/cifrado/secreto.h"` junto a los otros includes de `common/cifrado`.
2. Después de `constexpr cifrado::Argon2 kArgon2HuellaLenta{16 * 1024, 2};` agregá:
```cpp
using PruebaLenta = std::array<std::uint8_t, kBytesPruebaLenta>;

struct CodigoLento {
  std::array<std::uint8_t, kBytesHuellaLenta> busqueda{};
  PruebaLenta clave{};
  ~CodigoLento() { cifrado::borrar(clave); }
};

std::optional<CodigoLento> huella_lenta(const CodigoCorto& codigo);
std::optional<PruebaLenta> prueba_lenta(const PruebaLenta& clave, const cifrado::Huella::Bytes& huella_servidor);
bool prueba_lenta_valida(const CodigoLento& lento, const cifrado::Huella::Bytes& huella_servidor,
                         const PruebaLenta& prueba);
```

`kBytesHuellaLenta` y `kBytesPruebaLenta` (32 cada uno) ya están en `common/protocol/relay.h`; `cifrado::borrar(gsl::span<std::uint8_t>)` está en `common/cifrado/secreto.h`. Las tres funciones las define `huella_lenta.cpp` en otro pedido. `busqueda` es lo único que ve el relay; `clave` nunca sale de la PC y se borra sola.

Reglas: sin comentarios; no cambies ninguna otra declaración.
