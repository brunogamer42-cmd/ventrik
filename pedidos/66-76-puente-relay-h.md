# Pedido 66-76: `src/server/puente_relay.h`, el puente conoce el tope de conexiones del servidor

Archivo que ya existe: devolvelo entero, con solo estos cambios. No toques nada más.

1. En la parte pública de `class PuenteRelay`, después de `protocolo::EstadoRelay estado() const { return estado_; }`, agregá:
```cpp
  void tope_de_conexiones(std::size_t tope) { tope_conexiones_ = tope; }
```
2. En la parte privada, después de `std::map<protocolo::Pase32, Entregada> entregadas_;`, agregá:
```cpp
  std::size_t tope_conexiones_ = 0;
```
3. Agregá `#include <cstddef>` junto a los otros includes de la biblioteca estándar.

`cerrar()` no toca `tope_conexiones_`. Lo usa `puente_relay_personas.cpp` en otro pedido; el servidor lo pone con sus `conexiones_maximas`.

Reglas: sin comentarios; no cambies ninguna otra declaración.
