# Pedido: programa.cpp, arreglos de la revisión de seguridad

Archivo: `src/client/ui/programa.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Son cuatro cambios chicos, todos en lo que se agregó para los archivos ya bajados.

## Por qué

Un revisor que no escribió el código encontró: un archivo que no es una subida propia se podía abrir sin comprobar si `Recordados::abrir` no lo encontraba; un resultado podía pisar un aviso que estaba abierto; la carpeta de descargas se pedía a Windows una vez por archivo; y la bajada sola no miraba la huella.

## Cambio 1: pedidos_de_archivos, la carpeta una sola vez

En el bloque `if (recordados_) { bool alguna = false; for (... pedido.comprobar) ... }`: si `pedido.comprobar` no está vacía, pedí `carpeta_de_descargas()` una sola vez antes del `for` (en una variable `const std::wstring carpeta`) y pasá esa variable a `recordados_->comprobar`.

## Cambio 2: pedidos_de_archivos, abrir

Hoy:

```cpp
    if (pedido.abrir &&
        !(recordados_ && recordados_->abrir(*pedido.abrir, pedido.abrir_sin_huella, servidor_.archivos))) {
      cliente::abrir_archivo(ventana_.hwnd(), *pedido.abrir);
    }
```

Ahora se abre directo **solo** si no es un archivo bajado y sí es una subida propia: si `pedido.abrir` y no (`recordados_` y `recordados_->abrir(...)`), y además en `servidor_.archivos` hay una vista con `subida == true` y `ruta == *pedido.abrir` (`std::any_of`), recién ahí `cliente::abrir_archivo(ventana_.hwnd(), *pedido.abrir);`. Si no, no se abre.

## Cambio 3: aplicar_recordados, no pisar un aviso abierto

En los casos `AlAbrir::preguntar_sin_huella` y `AlAbrir::avisar_cambio`, solo si `servidor_.por_abrir.empty()` (si hay otro aviso abierto, no se toca). Y en `preguntar_sin_huella`, `servidor_.por_abrir_sin_marca = resultado.sin_marca;` (en lugar de `false`).

## Cambio 4: bajar_solo mira la huella

Hoy `if (cliente::bajada_de(guardados_, pendiente_, mensaje.adjunto->id) != nullptr) { return; }`. Ahora solo se saltea si esa bajada recordada existe **y** su `huella` es la de `mensaje.adjunto->huella`.

## Qué no hacer

- No cambies nada más.
- Sin comentarios, sin `memcpy`/`strcpy`/`sprintf`/`new`/`delete`, sin tabulaciones.

## Prueba

`programa.cpp` no se prueba solo: tiene que compilar en las dos versiones y pasar las de `tests/prueba_bajados.cpp` y las de tarjetas de `tests/prueba_pantallas.cpp`.
