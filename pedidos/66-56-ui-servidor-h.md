# Pedido 66-56: `src/client/ui/servidor.h`, la sala sabe si entró por el relay

Archivo grande que ya existe: cambiá solo esto, con un bloque BUSCAR/REEMPLAZAR. No toques nada más.

En `struct PantallaServidor`, después de `std::string direccion;`, agregá:
```cpp
  bool por_relay = false;
```
Lo usa `servidor.cpp` en otro pedido (la barra de abajo dice "por el relay").

Reglas: sin comentarios; no cambies includes ni ninguna otra declaración.
