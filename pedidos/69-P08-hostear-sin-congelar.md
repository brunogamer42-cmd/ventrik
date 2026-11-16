# Pedido: abrir Hostear no congela la ventana

Archivo: `src/client/ui/programa.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Es un solo cambio, en la función `abrir_hostear`.

## Cambio

En `abrir_hostear(PantallaHostear pantalla)`, la línea:

```cpp
    prueba_red_.parar();
```

pasa a ser:

```cpp
    prueba_red_.cancelar();
```

La línea de abajo, `prueba_red_.resultado();`, queda igual. `prueba_red_.parar()` en otras funciones no cambia.

## Qué no hacer

- Ningún otro cambio, ni de formato.
- Sin comentarios.
