# Pedido: Hostear tira el resultado de una prueba cancelada

Archivo: `src/client/ui/programa.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Es un solo cambio, en la función `cuadro()`.

## Cambio

En `cuadro()`, dentro de `if (en_hostear_) {`, esta línea:

```cpp
      if (auto hecho = prueba_red_.resultado()) {
```

pasa a ser:

```cpp
      if (auto hecho = prueba_red_.resultado(); hecho && hostear_.red.probando) {
```

Así el resultado solo se usa si la pantalla está esperando uno; si no, es de una prueba cancelada y se tira.

## Qué no hacer

- Ningún otro cambio, ni de formato.
- Sin comentarios.
