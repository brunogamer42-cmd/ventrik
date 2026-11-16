# Pedido 69-R04: con CGNAT, varias personas detrás de una IPv4 pueden empezar puentes a la vez

Archivo a devolver entero: `src/relay/opciones.h`.

## Qué cambiar (solo esto)

En `struct OpcionesRelay`, la línea `std::size_t medias_por_ip = 1;` pasa a ser `std::size_t medias_por_ip = 4;`. Nada más: el tope sigue contando por bloques (/64, /56 y /48, con 4, 8 y 16), y las medias por servidor siguen topadas en `medias_por_servidor = 4`.

## Qué no hacer
- No tocar ningún otro campo, valor, include ni el orden.
- Sin comentarios.

## Prueba
`tests/prueba_relay_partes.cpp`, caso «Arreglos 69 del relay: con CGNAT varias personas de una IPv4 empiezan puentes a la vez», más «Los puentes del relay…» y «Los arreglos del relay…», que tienen que seguir pasando.
