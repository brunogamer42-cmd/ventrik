# Pedido: probar_desde_internet.cpp descarta lo resuelto que no es aceptable

Archivo: `src/client/probar_desde_internet.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Es un solo cambio chico, en la función `probar_desde_internet`.

## Cambio

1. Después de la línea `#include "client/probar_desde_internet.h"`, agregá:

```cpp
#include "client/direcciones_aceptables.h"
```

2. En `probar_desde_internet`, la línea:

```cpp
    destinos = red::resolver(relay.camino.nombre, relay.camino.direccion.puerto);
```

pasa a ser:

```cpp
    destinos = solo_aceptables(red::resolver(relay.camino.nombre, relay.camino.direccion.puerto));
```

`solo_aceptables` ya existe en `client/direcciones_aceptables.h` (`namespace ventrik::cliente`): `inline std::vector<red::Direccion> solo_aceptables(std::vector<red::Direccion> direcciones);` y saca las direcciones que no pasan `protocolo::es_direccion_aceptable` con las reglas de esta PC (nada de esta PC ni de redes privadas ajenas).

## Qué no hacer

- Ningún otro cambio, ni de formato. Sin comentarios.
