# Pedido: el testigo de voz vale desde el /64 del servidor y el camino viejo se olvida si cambia de IP (src/relay/voz_caminos.cpp)

Archivo: `src/relay/voz_caminos.cpp` (está entero en el contexto). Devolvelo entero.

## Por qué

1. Con IPv6, Windows cambia la dirección temporal: la conexión TLS del servidor sigue con la vieja y su UDP sale por la nueva, del mismo /64. Hoy el testigo se compara con la IP exacta y el servidor pierde la voz por el relay.
2. Si el servidor se vuelve a anotar desde otra IP, el camino confirmado viejo sigue valiendo hasta que vence, y la voz va a una dirección que ya no es suya.

## Qué cambiar

`ventrik::relay::bloque_de(const red::Direccion& ip, std::uint8_t bits)` está en `relay/filtros.h` (agregá `#include "relay/filtros.h"`): devuelve un `red::ClaveDeIp` (std::array de 16 bytes) con la IP cortada a `bits`; con 64, una IPv4 queda entera (/32) y una IPv6 queda en su /64.

1. En la sobrecarga de tres parámetros de `VozDelRelay::servidor_nuevo`, antes de `camino(servidor)->ip = ip;`: si el camino tiene `confirmado` y `bloque_de(*confirmado, 64) != bloque_de(ip, 64)`, hacé `confirmado.reset()`. Usá un puntero local a `camino(servidor)` para no buscarlo dos veces.
2. En `VozDelRelay::control`, rama `TipoDeControlUdp::testigo`, cambiá `!red::misma_ip(origen, *encontrado->ip)` por `bloque_de(origen, 64) != bloque_de(*encontrado->ip, 64)`.

## Qué no hacer

- No cambies nada más: ni la sobrecarga de dos parámetros, ni la rama `eco`, ni `aviso`, ni `vencer`, ni el orden de las funciones.
- Sin comentarios.
