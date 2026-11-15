# Pedido 66-17: huellas lentas en `src/server/base.h`

Archivo: `src/server/base.h`. Solo se AGREGA; todo lo que no se nombra acá queda letra por letra.

## Lo que se agrega

1. Include: `#include "common/protocol/relay.h"` junto a los otros includes del proyecto, después de `#include "common/protocol/pedidos.h"`. De ahí salen `protocolo::kBytesHuellaLenta` (32) y `cifrado::Huella::Bytes`.

2. En `struct InvitacionNueva`, después de `bool un_solo_uso = false;`:

```cpp
  std::optional<std::array<std::uint8_t, protocolo::kBytesHuellaLenta>> huella_lenta;
  cifrado::Huella::Bytes relay_lenta{};
```

3. Una estructura nueva justo después del cierre de `struct InvitacionGuardada { ... };`:

```cpp
struct HuellaLentaGuardada {
  std::array<std::uint8_t, protocolo::kBytesHuellaLenta> huella_lenta{};
  std::uint64_t vence_ms = 0;
};
```

4. En `class Base`, público, justo después de `std::size_t borrar_invitaciones_vencidas(std::uint64_t ahora_ms);`:

```cpp
  std::vector<HuellaLentaGuardada> huellas_lentas(const cifrado::Huella::Bytes& relay, std::uint64_t ahora_ms);
```

## Qué no hacer

- Nada de comentarios. No definas `huellas_lentas` en el `.h` (el cuerpo va en `base_invitaciones.cpp`, otro pedido).
- No cambies nada más de `base.h` ni ningún `.cpp`.
- Devolvé `src/server/base.h` entero.
