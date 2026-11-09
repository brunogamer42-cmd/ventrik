# Pedido: la vista de un archivo lleva su huella y los estados de "ya bajado"

Archivo: `src/client/motor_de_archivos.h` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales.

## Por qué

Ventrik va a recordar los archivos que bajó y, al volver a entrar, a comprobar la huella SHA-256 del archivo de la carpeta antes de mostrarlo como descargado. La pantalla dibuja las tarjetas a partir de `VistaDeArchivo`; para eso necesita la huella de lo bajado y tres estados nuevos.

## Cambios, y nada más

1. En `enum class Fase`, agregá `comprobando` **al final** (después de `fallo`): `{ en_cola, preparando, contrasena, pasando, analizando, lista, fallo, comprobando }`.
2. En `enum class Falla`, agregá **al final** (después de `windows_lo_bloqueo`), en este orden: `cambio_en_la_carpeta`, `no_esta_en_la_carpeta`.
3. En `struct VistaDeArchivo`, agregá **al final** (después de `bool sin_marca = false;`), en este orden:

```cpp
  protocolo::HuellaArchivo huella{};
  bool sin_huella = false;
```

## Qué no hacer

- No cambies el orden ni el valor de nada de lo que ya existe (lo nuevo va siempre al final), ni los `#include`.
- No toques `motor_de_archivos.cpp` (otra corrida llena la huella).
- Sin comentarios, sin `memcpy`/`strcpy`/`sprintf`/`new`/`delete`, sin tabulaciones.

## Prueba

Las de `tests/prueba_motor_de_archivos.cpp` y `tests/prueba_hilo_de_archivos.cpp`, que no cambian: todo tiene que seguir compilando y andando igual.
