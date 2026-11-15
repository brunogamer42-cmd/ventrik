# Pedido: un llamado nuevo para "el servidor está lleno" (src/relay/puentes.h)

Archivo: `src/relay/puentes.h` (está entero en el contexto). Devolvelo entero.

## Por qué

Cuando un servidor ya tiene todos sus puentes a medias o todas sus personas, el relay corta al que llega y se lo anota como un fallo de esa IP. A los 5 fallos, la IP queda bloqueada 5 minutos. Así, un atacante que llena los 4 lugares a medias de un servidor logra que la gente de verdad que reintenta quede bloqueada. Estar lleno no es culpa del que llega: hace falta distinguirlo de un saludo malo.

## Qué cambiar, y nada más

La línea

```cpp
enum class Llamado { esperar, avisar_al_servidor, cortar };
```

pasa a

```cpp
enum class Llamado { esperar, avisar_al_servidor, cortar, lleno };
```

## Qué no hacer

- No toques ninguna otra línea. Sin comentarios.
