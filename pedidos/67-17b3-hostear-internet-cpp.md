# 67-17b3: lo de abajo de la caja va alineado con la caja (src/client/ui/hostear_internet.cpp)

Solo cambia `dibujar_desde_internet`; el resto del archivo queda igual, letra por letra.

1. Debajo de la caja nada lleva sangría: sacá `const float ix = x + px(14);` y `const float iancho = ancho - px(28);` de `dibujar_desde_internet` y usá `x` donde decía `ix` y `ancho` donde decía `iancho` (el botón Probar, las notas y las casillas). En `caja_y_filas` no toques nada.
2. La nota `Clave::hostear_red_sin_relays` va `px(8)` debajo del botón: en el `if (!hay_relay)` que va después de `y += px(36);`, cambiá `y += px(44);` por `y += px(8);`.

Nada más.

## Reglas
Sin comentarios.

## Prueba
`tests/prueba_pantallas_red.cpp`: «Conexión: *».
