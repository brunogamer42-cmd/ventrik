# Pedido 69-S14: sacar los includes repetidos al principio de upnp.cpp

Archivo a devolver entero: `src/server/upnp.cpp`.

## Qué pasa hoy
Las primeras cuatro líneas del archivo son `#include <winsock2.h>`, `#include <windows.h>`, `#include <iphlpapi.h>` y una línea vacía, antes de `#include "server/upnp.h"`. Esos mismos tres includes ya están más abajo, después de `<vector>` y antes de `<miniupnpc.h>`.

## Qué cambiar (solo esto)
Borrar esas cuatro primeras líneas, para que el archivo empiece con `#include "server/upnp.h"`. Los tres includes de más abajo quedan como están (en ese orden: `<winsock2.h>`, `<windows.h>`, `<iphlpapi.h>`).

## Qué no hacer
- No tocar ninguna otra línea del archivo.
- Sin comentarios.

## Prueba
`tests/prueba_69_servidor_upnp.cpp` («Filtro69S11*») y los casos «UPnP*», «trabajar_upnp*» y «El host del modem*» de `tests/prueba_upnp.cpp`, que tienen que seguir pasando.
