# Pedido 66-90: `src/client/ui/programa.cpp`, las dos búsquedas con `sala_ ?` también usan la huella

Archivo: `src/client/ui/programa.cpp` (está entero en el contexto; es muy grande). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Solo cambian las dos líneas de abajo: no cambies, ordenes, reformatees ni borres ninguna otra.

Contexto: `cliente::buscar_guardado` tiene una versión de 3 argumentos, `buscar_guardado(Guardados&, const red::Direccion&, const cifrado::Huella::Bytes& huella)`. `pendiente_` es un `cliente::ServidorGuardado` con los campos `direccion` y `huella` (`cifrado::Huella::Bytes`). El resto del archivo ya la usa.

## Cambios (línea vieja entera → línea nueva entera)

1. La línea
```cpp
    if (auto* guardado = sala_ ? cliente::buscar_guardado(guardados_, pendiente_.direccion) : nullptr) {
```
pasa a
```cpp
    if (auto* guardado = sala_ ? cliente::buscar_guardado(guardados_, pendiente_.direccion, pendiente_.huella) : nullptr) {
```

2. La línea
```cpp
      if (auto* guardado = sala_ ? cliente::buscar_guardado(guardados_, pendiente_.direccion) : nullptr;
```
pasa a
```cpp
      if (auto* guardado = sala_ ? cliente::buscar_guardado(guardados_, pendiente_.direccion, pendiente_.huella) : nullptr;
```

Si usás bloques BUSCAR/FIN, cada BUSCAR tiene que ser la línea vieja entera, copiada tal cual de arriba.

Reglas: sin comentarios; no cambies includes ni ninguna otra línea; C++17 de VS 2017.
