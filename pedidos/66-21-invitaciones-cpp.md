# Pedido 66-21: `sumar_huella_lenta` en `src/server/invitaciones.cpp`

Archivo: `src/server/invitaciones.cpp`. Solo se AGREGA; lo que hay queda letra por letra.

Declarada en server/invitaciones.h:

```cpp
void sumar_huella_lenta(InvitacionNueva& nueva, const protocolo::CodigoCorto& codigo, const protocolo::ConfigDeRed& red);
```

Lo que se usa (ya existe, en common/protocol/huella_lenta.h, namespace `ventrik::protocolo`):

```cpp
std::optional<std::array<std::uint8_t, kBytesHuellaLenta>> huella_lenta(const CodigoCorto& codigo,
                                                                       const cifrado::Huella::Bytes& huella_relay);
```

`InvitacionNueva` tiene `std::optional<std::array<std::uint8_t, protocolo::kBytesHuellaLenta>> huella_lenta;` y `cifrado::Huella::Bytes relay_lenta{};`. `ConfigDeRed` tiene `bool usar_relay` y `std::vector<RelayConocido> relays`; `RelayConocido` tiene `cifrado::Huella::Bytes huella`.

## Comportamiento

1. Include nuevo: `#include "common/protocol/huella_lenta.h"`.
2. Al final del namespace `ventrik::servidor` (fuera del anónimo), `sumar_huella_lenta`:
   - si `!red.usar_relay || red.relays.empty()`, vuelve sin tocar `nueva`;
   - `auto lenta = protocolo::huella_lenta(codigo, red.relays.front().huella);` si no tiene valor, vuelve sin tocar `nueva`;
   - si tiene: `nueva.huella_lenta = *lenta;`, `nueva.relay_lenta = red.relays.front().huella;` y al final `cifrado::borrar(*lenta);` (la misma `cifrado::borrar` que ya usa este archivo).

## Qué no hacer

- Nada de comentarios. No cambies las funciones que hay. Nunca registres la huella lenta ni el código.
- Solo `relays.front()`: no recorras la lista.
- Devolvé `src/server/invitaciones.cpp` entero.
