# Pedido 66-77: `src/server/puente_relay_personas.cpp`, nunca más personas por el relay que conexiones tiene el servidor

Archivo que ya existe: devolvelo entero, con solo este cambio. No toques nada más.

`PuenteRelay` ya tiene el miembro privado `std::size_t tope_conexiones_` (lo pone `tope_de_conexiones(std::size_t)`).

En `PuenteRelay::recibir_personas`, la condición
```cpp
entregadas_.size() >= static_cast<std::size_t>(anotado->tope_personas)
```
pasa a ser
```cpp
entregadas_.size() >= std::min(static_cast<std::size_t>(anotado->tope_personas), tope_conexiones_)
```
Sumá `#include <algorithm>` si no está.

Reglas: sin comentarios; no cambies ninguna otra línea.
