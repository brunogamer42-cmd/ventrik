# Pedido: el programa recuerda los archivos bajados (programa.cpp)

Archivo: `src/client/ui/programa.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Son seis cambios chicos. `src/client/bajados.h` (en el contexto) ya tiene `cliente::Recordados`, `cliente::CambiosDeRecordados`, `cliente::AlAbrir` y `cliente::al_abrir`; `guardados.h`, `bajada_de`; y `servidor.h`, `PantallaServidor::recordados`, `por_abrir_sin_huella`, `por_abrir_cambio`, `PedidoServidor::comprobar` y `PedidoServidor::abrir_sin_huella`.

## Por qué

Ventrik se olvidaba de los archivos que bajó al cerrarse o reconectarse. Ahora `Recordados` anota cada bajada terminada en `programa.dat`, y al volver a entrar comprueba la huella SHA-256 de cada archivo del chat (en un hilo aparte, de baja prioridad) antes de mostrarlo como descargado. Antes de abrir un archivo bajado lo comprueba otra vez: solo lo abre si la huella coincide (o si el usuario aceptó abrirlo por nombre y tamaño), y si cambió avisa. Vive lo mismo que el hilo de archivos: se crea al entrar a un servidor y se destruye al salir.

## Cambio 1: include y miembros

- `#include "client/bajados.h"` junto a los otros `"client/..."`, en orden alfabético.
- Justo después de `std::unique_ptr<cliente::HiloDeArchivos> archivos_;`:

```cpp
  std::unique_ptr<cliente::Recordados> recordados_;
  bool recordados_nuevos_ = false;
```

## Cambio 2: crear y destruir

- Donde se crea el hilo de archivos al entrar (`archivos_ = std::make_unique<cliente::HiloDeArchivos>(opciones_de_archivos());` y la línea siguiente, `archivos_->retomar(...)`), justo después de `retomar`: `recordados_ = std::make_unique<cliente::Recordados>([this] { avisar(); });`.
- En `cerrar()`, justo después del bloque `if (archivos_) { ... }`: `recordados_.reset();`.

## Cambio 3: aplicar lo que cambió

Una función privada nueva, junto a `atender_archivos`:

```cpp
  bool aplicar_recordados(cliente::CambiosDeRecordados cambios) {
```

- Si `cambios.vistas`: `servidor_.recordados = recordados_->vistas();`.
- Si `cambios.guardar`: `guardar();`.
- Para cada `r` de `cambios.para_abrir`, según `cliente::al_abrir(r)`:
  - `AlAbrir::abrir`: `cliente::abrir_archivo(ventana_.hwnd(), r.ruta);`.
  - `AlAbrir::preguntar_sin_huella`: `servidor_.por_abrir = r.ruta;`, `por_abrir_sin_huella = true`, `por_abrir_sin_marca = false`, `por_abrir_cambio = false`.
  - `AlAbrir::avisar_cambio`: `servidor_.por_abrir = r.ruta;`, `por_abrir_cambio = true`, `por_abrir_sin_huella = false`, `por_abrir_sin_marca = false`.
- Devuelve `cambios.vistas || !cambios.para_abrir.empty()`.

## Cambio 4: atender_archivos

- Dentro de `if (novedades.vistas) { ... }`, después de `cambio = true;`: si `recordados_`, `aplicar_recordados(recordados_->anotar(servidor_.archivos, guardados_, pendiente_));`.
- Justo antes del `return cambio;` final: si `recordados_`, `cambio = aplicar_recordados(recordados_->tomar(guardados_, pendiente_)) || cambio;` y después `cambio = std::exchange(recordados_nuevos_, false) || cambio;`.

## Cambio 5: pedidos_de_archivos

- Después del `if (!archivos_) { return; }` y antes de `if (pedido.elegir_archivo && sala_)`: si `recordados_`, para cada `adjunto` de `pedido.comprobar`, `recordados_->comprobar(adjunto, guardados_, pendiente_, carpeta_de_descargas())`; si alguna devolvió `true`, `servidor_.recordados = recordados_->vistas();`, `recordados_nuevos_ = true;` y `avisar();` (así se dibuja "Comprobando el archivo…" enseguida).
- El bloque de `pedido.abrir` queda: si `pedido.abrir` y **no** (`recordados_` y `recordados_->abrir(*pedido.abrir, pedido.abrir_sin_huella, servidor_.archivos)`), `cliente::abrir_archivo(ventana_.hwnd(), *pedido.abrir);`. (Si es un archivo bajado, lo abre `aplicar_recordados` cuando la comprobación da bien; si no, como hoy.)

## Cambio 6: bajar_solo

Justo después de `if (guardado == nullptr) { return; }`: si `cliente::bajada_de(guardados_, pendiente_, mensaje.adjunto->id) != nullptr`, `return;` (ya está bajado: no se baja de nuevo ni se cuenta en el tope del día).

## Qué no hacer

- No cambies nada más, ni el orden de lo que ya existe.
- No llames a `abrir_archivo` en ningún otro lugar.
- Sin comentarios, sin `memcpy`/`strcpy`/`sprintf`/`new`/`delete`, sin tabulaciones.

## Prueba

`programa.cpp` no se prueba solo: tiene que compilar en las dos versiones y pasar las de `tests/prueba_bajados.cpp` (que prueban `Recordados`, lo que este cambio usa) y las de tarjetas de `tests/prueba_pantallas.cpp`.
