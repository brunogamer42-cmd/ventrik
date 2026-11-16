# Pedido: recordar_relay no agrega relays

Archivo: `src/client/relay_elegido.cpp` (está entero en el contexto). Devolvelo **entero**. Cambiá solo la función `recordar_relay`; no cambies su firma (`relay_elegido.h` la fija).

## Qué pasa hoy

`recordar_relay` inserta al frente de `guardados.relays` cualquier relay que llega en una invitación, pisa el nombre y el camino del que el usuario cargó a mano, y recorta la lista.

## Cómo tiene que quedar

- Busca en `guardados.relays` el que tiene la misma `huella` que `relay`.
- Si no hay ninguno: no hace nada (nunca agrega).
- Si lo hay y su `nombre` está vacío: le pone `relay.nombre`.
- Nunca cambia el `camino`, el orden ni el tamaño de la lista.

## Qué no hacer

- No toques `elegir_relay` ni `relay_para_codigo`.
- Sin comentarios. No agregues `#include`.
