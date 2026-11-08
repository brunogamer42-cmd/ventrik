# Pedido: trabar_base deja la base legible para la caja

Archivo: `src/common/antivirus/base.cpp` (está entero en el contexto). Devolvelo **entero**, igual salvo dos líneas nuevas.

## Por qué

La base de virus está en `%LOCALAPPDATA%\Ventrik\ClamAV\base`. Si esa carpeta hereda permiso para un paquete de aplicación ajeno (medido en esta PC: otra app se lo dio en `AppData`), clamscan en la caja (integridad baja) no puede leer los `.cvd` y todo análisis da "no se pudo analizar". `trabar_base` corre antes de cada análisis con la carpeta de la base: ahí se le suma lectura para "todos los paquetes", lo que arregla también las bases ya instaladas.

## Cambios (y nada más)

1. Agregá `#include "common/antivirus/caja.h"` justo antes de `#include "common/archivos.h"`.
2. En `trabar_base`, justo después de

```cpp
  if (carpeta_base.empty()) {
    return Problema::sin_base;
  }
```

agregá esta línea:

```cpp
  permitir_lectura_a_los_paquetes(carpeta_base);
```

`permitir_lectura_a_los_paquetes` está declarada en `common/antivirus/caja.h` (en el contexto) dentro de `namespace ventrik::antivirus`, el mismo de `trabar_base`. Devuelve `bool` y acá no importa: si no puede (antes de Windows 8, o la carpeta no existe todavía), el resto sigue igual que antes.

## Qué no hacer

- No cambies ninguna otra línea ni ninguna otra función (`instalar_base` y las demás quedan iguales).
- Sin comentarios ni otro código.

## Pruebas

`tests/prueba_caja_con_internet.cpp` (en el contexto): "ClamAV real lee su base aunque la carpeta herede permiso para un paquete ajeno*" (hoy da "no se pudo"); además las de la base y de ClamAV real de `tests/prueba_antivirus.cpp` tienen que seguir pasando.
