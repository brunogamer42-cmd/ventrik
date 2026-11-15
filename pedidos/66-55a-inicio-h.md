# Pedido 66-55a: `src/client/ui/inicio.h`, el nombre del relay para el código corto

Archivo que ya existe: devolvelo entero, con solo este cambio. No toques nada más.

En `struct PantallaInicio`, después de `std::string otro_enlace;`, agregá:
```cpp
  std::string relay_del_codigo;
```
Es el nombre del relay que se usaría con un código corto; vacío quiere decir que no hay relay guardado. Lo usa `inicio.cpp` en otro pedido.

Reglas: sin comentarios; no cambies includes ni ninguna otra declaración.
