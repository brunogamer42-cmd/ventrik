# Pedido: la prueba desde internet se puede volver a empezar enseguida de cancelarla

Archivo: `src/client/prueba_en_curso.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Es **una sola línea**.

## Para qué

La pantalla va a dejar de hacer `parar()` (que espera al hilo y congela la ventana si el trabajo está resolviendo un nombre): va a hacer `cancelar()`, y la espera al hilo queda para la próxima vez que se empiece o para el destructor.

## Cambio

En `PruebaEnCurso::empezar`, la primera línea

```cpp
  if (probando_) return false;
```

pasa a ser

```cpp
  if (probando_ && !cortar_) return false;
```

La línea siguiente (`if (hilo_.joinable()) hilo_.join();`) ya espera a la prueba cancelada antes de arrancar la nueva, y lo que sigue ya vacía el resultado viejo. Nada más cambia.

## Qué no hacer

- Ningún otro cambio. Sin comentarios.
