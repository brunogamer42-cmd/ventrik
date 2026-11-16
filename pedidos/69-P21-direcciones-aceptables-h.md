# Pedido: filtrar lo que devuelve resolver

Archivo nuevo: `src/client/direcciones_aceptables.h`. Devolvelo **entero**. Es un archivo chico, solo de cabecera.

## Qué tiene que tener

- `#pragma once`, después `#include <algorithm>`, `#include <vector>` y `#include "client/invitacion.h"` (ese ya trae `red::Direccion`, `protocolo::es_direccion_aceptable` y `reglas_de_esta_pc()`).
- En `namespace ventrik::cliente`, una sola función:

```cpp
inline std::vector<red::Direccion> solo_aceptables(std::vector<red::Direccion> direcciones);
```

- Arma una vez `const auto reglas = reglas_de_esta_pc();` y saca de `direcciones` (con `std::remove_if` y `erase`) cada `d` para la que `protocolo::es_direccion_aceptable(d, reglas)` da false. Devuelve lo que queda, en el mismo orden.
- Con la lista vacía devuelve vacía.

## Qué no hacer

- Nada más en el archivo. Sin comentarios. Ningún otro `#include`.
