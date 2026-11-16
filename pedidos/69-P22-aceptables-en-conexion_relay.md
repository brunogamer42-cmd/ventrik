# Pedido: conexion_relay.cpp descarta lo resuelto que no es aceptable

Archivo: `src/client/conexion_relay.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Es un solo cambio chico, en la función `abrir_por_relay`.

## Cambio

1. Después de la línea `#include "client/conexion.h"`, agregá:

```cpp
#include "client/direcciones_aceptables.h"
```

2. En `abrir_por_relay`, la línea:

```cpp
    destinos = red::resolver(relay.nombre, relay.direccion.puerto);
```

pasa a ser:

```cpp
    destinos = solo_aceptables(red::resolver(relay.nombre, relay.direccion.puerto));
```

`solo_aceptables` ya existe en `client/direcciones_aceptables.h` (`namespace ventrik::cliente`): `inline std::vector<red::Direccion> solo_aceptables(std::vector<red::Direccion> direcciones);` y saca las direcciones que no pasan `protocolo::es_direccion_aceptable` con las reglas de esta PC (nada de esta PC ni de redes privadas ajenas).

## Qué no hacer

- Ningún otro cambio, ni de formato. Sin comentarios.
