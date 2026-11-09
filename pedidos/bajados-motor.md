# Pedido: las vistas del motor llevan la huella del archivo

Archivo: `src/client/motor_de_archivos.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Es un cambio de una línea.

## Por qué

`VistaDeArchivo` (en `motor_de_archivos.h`, en el contexto) ahora tiene, al final, `protocolo::HuellaArchivo huella{};` y `bool sin_huella = false;`. Cuando una bajada termina, el programa la anota en `programa.dat` con su huella SHA-256 (la que ya se comprobó en `terminar_bajada`), así que la vista tiene que llevarla.

## Cambio

En `MotorDeArchivos::vistas()`, la lista que arma cada vista termina hoy en `t.ruta, t.sin_marca}`. Agregale `t.huella` después de `t.sin_marca`:

```cpp
      lista.push_back(
          {t.id, t.subida, t.canal, t.archivo, t.nombre, t.tamano, t.hecho, t.fase, t.falla, t.motivo, t.estado, t.ruta,
           t.sin_marca, t.huella});
```

`sin_huella` queda en `false` (no se nombra).

## Qué no hacer

- No cambies ninguna otra línea ni función.
- Sin comentarios, sin `memcpy`/`strcpy`/`sprintf`/`new`/`delete`, sin tabulaciones.

## Prueba

`tests/prueba_motor_de_archivos.cpp`, "Una bajada recibe los pedazos en orden, comprueba la huella y recién ahí toma su nombre": ahora además exige que la vista de la bajada terminada tenga la huella del adjunto. Y las demás del motor y del hilo de archivos, sin cambios.
