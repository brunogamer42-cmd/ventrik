# Pedido 66-07: `src/common/protocol/huella_lenta.h` (archivo nuevo)

Archivo nuevo: `src/common/protocol/huella_lenta.h`. Es exactamente esto (sin comentarios):

```cpp
#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "common/cifrado/huella.h"
#include "common/cifrado/sobre.h"
#include "common/protocol/caminos.h"
#include "common/protocol/relay.h"

namespace ventrik::protocolo {

constexpr cifrado::Argon2 kArgon2HuellaLenta{16 * 1024, 2};

std::optional<std::array<std::uint8_t, kBytesHuellaLenta>> huella_lenta(const CodigoCorto& codigo,
                                                                       const cifrado::Huella::Bytes& huella_relay);

}
```

- `cifrado::Argon2` es `struct Argon2 { std::uint32_t memoria_kib; std::uint8_t vueltas; }` (en `common/cifrado/sobre.h`): 16 MiB y 2 vueltas.
- `kBytesHuellaLenta` (32) está en `common/protocol/relay.h`; `CodigoCorto` en `common/protocol/caminos.h`; `cifrado::Huella::Bytes` (32 B) en `common/cifrado/huella.h`.
- Solo la declaración: el cuerpo lo escribe otro pedido en `huella_lenta.cpp`.

## Qué no hacer

- Nada de comentarios, ninguna otra cosa en el archivo.
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX (si `constexpr` con inicialización por llaves de un struct agregado diera problema en VS2017, usar `constexpr cifrado::Argon2 kArgon2HuellaLenta = {16 * 1024, 2};`).
- Devolvé `src/common/protocol/huella_lenta.h` entero.
