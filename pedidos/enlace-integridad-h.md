# Pedido: declarar la función que mira la integridad del otro Ventrik

Archivo: `src/client/ui/ventana.h` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Es **una sola línea nueva** y nada más.

## Cambio

Justo después de la línea

```cpp
void mostrar_el_otro(const std::string& enlace);
```

agregá esta línea:

```cpp
bool tiene_igual_o_mas_integridad(DWORD proceso);
```

## Qué no hacer

- No cambies ninguna otra línea, include, declaración ni la clase `Ventana`.
- No agregues comentarios.
- No la definas acá: la definición va después en `ventana.cpp`, en otro pedido. Esta línea sola compila y enlaza porque todavía nadie la llama.
