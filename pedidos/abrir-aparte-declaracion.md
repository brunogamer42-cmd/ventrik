# Pedido: declarar en_otro_hilo_con_com en descargas.h

Archivo: `src/client/descargas.h` (está entero en el contexto). Devolvelo **entero**, igual salvo una línea nueva.

## Qué cambiar, y nada más

Justo después de la línea

```cpp
bool abrir_archivo(void* ventana, const std::wstring& ruta);
```

agregá una línea en blanco y esta declaración:

```cpp
bool en_otro_hilo_con_com(std::function<void()> tarea);
```

(queda dentro de `namespace ventrik::cliente`, antes de `bool mostrar_en_carpeta`). `<functional>` ya está incluido.

## Qué no hacer

- No cambies ninguna otra línea: ni espacios, ni el orden, ni los `#include`.
- No agregues comentarios ni código. La función se define en otra corrida, en `descargas.cpp`.
