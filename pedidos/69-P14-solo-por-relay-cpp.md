# Pedido: definir solo_por_relay

Archivo: `src/client/relay_elegido.cpp` (está entero en el contexto). Devolvelo **entero**. Agregá solo una función nueva al final de `namespace ventrik::cliente`; no cambies las otras.

## La función

```cpp
bool solo_por_relay(const red::Direccion& destino, const std::optional<protocolo::Camino>& relay,
                    const ServidorGuardado* guardado);
```

Dice si al servidor `destino` solo se llega por el relay (entonces no hay que probar TCP directo). Devuelve `true` si pasa cualquiera de estas:

1. `destino.puerto == 0`.
2. `relay` tiene valor y `red::normalizada(relay->direccion) == red::normalizada(destino)` (la dirección guardada es la del relay).
3. `guardado != nullptr`, `guardado->caminos.relay` tiene valor, su `camino.tipo == protocolo::TipoDeCamino::nombre` y `guardado->caminos.relay->camino.direccion.puerto == destino.puerto` (el relay es por nombre y la dirección guardada es la que resolvió ese nombre).

Si no, `false`.

`red::normalizada` está en `common/red/red.h`; si no llega por los `#include` de `relay_elegido.h`, agregá `#include "common/red/red.h"`.

## Qué no hacer

- Ningún otro cambio, ni de formato.
- Sin comentarios.
