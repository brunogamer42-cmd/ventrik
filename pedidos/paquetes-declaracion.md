# Pedido: declarar permitir_lectura_a_los_paquetes en caja.h

Archivo: `src/common/antivirus/caja.h` (está entero en el contexto). Devolvelo **entero**, igual salvo una línea nueva.

## Qué cambiar, y nada más

Justo después de la línea

```cpp
bool restringe_solo_la_escritura(void* token);
```

agregá una línea en blanco y esta declaración:

```cpp
bool permitir_lectura_a_los_paquetes(const std::wstring& carpeta);
```

(queda dentro de `namespace ventrik::antivirus`, antes de la `}` que lo cierra). `<string>` ya está incluido.

## Qué no hacer

- No cambies ninguna otra línea: ni espacios, ni el orden, ni los `#include`.
- No agregues comentarios ni código. La función se define en otra corrida, en `caja.cpp`.
