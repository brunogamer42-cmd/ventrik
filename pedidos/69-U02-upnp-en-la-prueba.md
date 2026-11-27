# Pedido 69-U02: la prueba de afuera no pide UPnP con el relay prendido

Archivo a devolver entero: `src/client/ui/hostear.h` (está entero en el contexto). Todas las demás líneas exactamente iguales. No cambia ninguna firma ni ningún otro archivo.

## Regla (docs/invariantes.md, «UPnP con el relay activado»)
Con el relay activado no se abre UPnP. Abrir UPnP con el relay activado hace que la conexión no ande (dato del dueño, 2026-11-17).

## Qué cambiar (solo esto)
Dentro de `namespace ventrik::ui {`, justo antes de la declaración de `dibujar_dialogo`, agregar exactamente:
```cpp
inline bool upnp_en_la_prueba(const protocolo::ConfigDeRed& config, bool sin_upnp) { return config.upnp && !config.usar_relay && !sin_upnp; }
```

## Qué no hacer
- Nada más en el archivo. Sin comentarios.

## Prueba
`PruebaAfueraSinUpnpConRelay69*` en `tests/prueba_hostear_red.cpp`.
