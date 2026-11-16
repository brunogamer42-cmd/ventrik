# Pedido: "Buscar de nuevo" enseguida de cancelar arranca otra búsqueda

Archivo: `src/client/busqueda_red_local.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Es **una sola línea**.

## Qué pasa hoy

`cancelar()` solo prende `cortar_` y no espera al hilo. Si enseguida se llama a `buscar`, `empezar` ve `buscando_` todavía en `true` y devuelve `false` sin buscar.

## Cambio

En `BusquedaRedLocal::empezar`, la primera línea

```cpp
  if (buscando_) return false;
```

pasa a ser

```cpp
  if (buscando_ && !cortar_) return false;
```

La línea siguiente (`if (hilo_.joinable()) hilo_.join();`) ya espera a que la búsqueda cancelada termine (mira `cortar_` cada 100 ms como mucho) antes de arrancar la nueva. Nada más cambia.

## Qué no hacer

- Ningún otro cambio. Sin comentarios.
