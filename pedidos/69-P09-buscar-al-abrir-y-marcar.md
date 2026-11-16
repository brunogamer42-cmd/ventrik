# Pedido: "Buscar en la red local al abrir" busca al abrir

Archivo: `src/client/ui/programa.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Es un solo cambio, en el constructor `Programa(Idioma idioma, Ventana& ventana, ...)`.

## Cambio

En el constructor, justo después del primer `refrescar_mios();` y antes de `if (entrada.size() == 3 || entrada.size() == 4) {`, agregá:

```cpp
    if (cliente::ajuste_o(guardados_, cliente::Ajuste::buscar_red_local_al_abrir, cliente::kBuscarRedLocalDeFabrica) != 0) {
      buscar_en_red_local();
    }
```

`buscar_en_red_local()` ya existe en la clase; no la cambies.

## Qué no hacer

- Ningún otro cambio, ni de formato.
- Sin comentarios. No agregues `#include`.
