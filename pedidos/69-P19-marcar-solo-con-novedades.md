# Pedido: Explorar marca los encontrados solo cuando hay novedades

Archivo: `src/client/ui/programa.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Es un solo cambio, en la función `cuadro()`.

## Cambio

En `cuadro()`, dentro de `if (en_explorar_) {`, estas líneas:

```cpp
      if (auto nuevos = busqueda_.novedades()) {
        explorar_.encontrados = std::move(*nuevos);
      }
      cliente::marcar(explorar_.encontrados, guardados_.servidores);
```

pasan a ser:

```cpp
      if (auto nuevos = busqueda_.novedades()) {
        explorar_.encontrados = std::move(*nuevos);
        cliente::marcar(explorar_.encontrados, guardados_.servidores);
      }
```

## Qué no hacer

- Ningún otro cambio, ni de formato.
- Sin comentarios.
