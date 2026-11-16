# Pedido: declarar solo_por_relay

Archivo: `src/client/relay_elegido.h` (está entero en el contexto). Devolvelo **entero**.

## Cambio

Agregá esta declaración justo después de la de `elegir_relay`, dentro de `namespace ventrik::cliente`:

```cpp
bool solo_por_relay(const red::Direccion& destino, const std::optional<protocolo::Camino>& relay,
                    const ServidorGuardado* guardado);
```

`red::Direccion`, `protocolo::Camino` y `ServidorGuardado` ya llegan por los `#include` que tiene el archivo; no agregues otros.

## Qué no hacer

- Ningún otro cambio, ni de formato.
- Sin comentarios.
