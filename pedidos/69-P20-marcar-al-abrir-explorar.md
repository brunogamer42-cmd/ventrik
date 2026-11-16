# Pedido: Explorar marca los encontrados al abrirse

Archivo: `src/client/ui/programa.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Es un solo cambio, en la función `cuadro()`.

## Cambio

En `cuadro()`, en el `switch` de acciones, este caso:

```cpp
      case Accion::explorar:
        en_explorar_ = true;
        buscar_en_red_local();
        break;
```

pasa a ser:

```cpp
      case Accion::explorar:
        en_explorar_ = true;
        buscar_en_red_local();
        cliente::marcar(explorar_.encontrados, guardados_.servidores);
        break;
```

## Qué no hacer

- Ningún otro cambio, ni de formato.
- Sin comentarios.
