# 67-17a: lo que calcula el paso Conexión (src/client/ui/hostear_red.cpp, nuevo)

Devolvé `src/client/ui/hostear_red.cpp` entero. Es nuevo y define **solo** tres funciones libres ya declaradas en `src/client/ui/hostear.h` (te lo paso de contexto): `poner_red`, `ip_local` y `resumen_de_red`, más la ayuda `solo_ip`. `dibujar_puerto_y_placa` y `dibujar_desde_internet` van en otros pedidos: no las definas. Corto: el archivo entero en menos de 90 líneas.

## Includes
`"client/ui/hostear.h"`, después `<string>`, `<vector>`, y después `"client/ui/theme.h"`, `"common/utf.h"`. Todo en `namespace ventrik::ui {`. Las funciones de ayuda que hagan falta van en un `namespace {` al principio.

## Funciones
Los textos salen siempre de `texto(idioma, Clave::...)` y `con_datos(plantilla, {...})`. Para medir: `px(...)`.

- Ayuda `solo_ip(const red::Direccion& direccion)`: `red::a_texto(direccion)` sin lo que va desde el último `':'` (incluido).
- `poner_red(red, config)`: `red.config = config;` y `poner(red.puerto, std::to_string(config.puerto));`.
- `ip_local(red)`: recorre `red.placas` (si `red.config.placa` no está vacío, solo la placa con ese `id`) y elige la primera IP con `para_invitar` y `familia == red::Familia::ipv4`, prefiriendo las de una placa con `de_salida`. Devuelve `solo_ip` de esa dirección, o `""` si no hay.
- `resumen_de_red(idioma, red, largo)`: el estado es
  - `ocultar_ip` → `hostear_red_resumen_relay`;
  - si no, con `red.prueba` y `alcance == cliente::Alcance::responde` → `hostear_red_resumen_abierto`;
  - con `alcance == cliente::Alcance::no_responde` → `usar_relay ? hostear_red_resumen_relay : hostear_red_resumen_cerrado`;
  - si no → `hostear_red_resumen_sin_probar`.
  Devuelve `con_datos(texto(idioma, largo ? Clave::hostear_conexion_resumen : Clave::hostear_conexion_abajo), {std::to_string(red.config.puerto), estado})`.

## Reglas
Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete. Usá solo funciones que ya existen (las de `piezas.h`, `textos.h`, `utf.h`, `firewall.h`, `red.h`). Nada de hilos ni de llamadas a Windows: los datos ya vienen en `red`.

## Prueba
`tests/prueba_pantallas_red.cpp`: «Conexión: poner_red, ip_local y el resumen».
