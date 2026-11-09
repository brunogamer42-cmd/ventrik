# Pedido: bajados.cpp, arreglos de la revisión de seguridad

Archivo: `src/client/bajados.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales salvo lo que sigue. `bajados.h` (en el contexto) ya tiene `Comprobador::en_curso_` (`std::optional<PedidoDeComprobacion>`), `Comprobador::para_abrir_esperando_` (`std::atomic<bool>`), `Recordados::pisadas_por` y `Recordados::guardar_pendiente_`.

## Por qué

Un revisor que no escribió el código encontró estos problemas. Cada uno tiene una prueba nueva en `tests/prueba_bajados.cpp`.

## 1. Último recurso solo si el archivo está trabado (comprobar_archivo)

Hoy, cualquier error al abrir que no sea "no existe" se toma como "trabado" y el archivo se acepta solo por nombre y tamaño. Eso incluye un archivo sin permiso de lectura que otra cuenta haya dejado con el mismo nombre y tamaño.

- Si `GetFileAttributesExW` falla: con `GetLastError() == ERROR_SHARING_VIOLATION`, usá `FindFirstFileW` como hoy; con **cualquier otro error**, `no_esta` (nada de `FindFirstFileW`, que interpreta `*` y `?` como comodines).
- `CreateFileW` comparte solo `FILE_SHARE_READ | FILE_SHARE_DELETE` (sin `FILE_SHARE_WRITE`): así nadie puede escribirlo mientras se suma. Si falla: `no_esta` con `ERROR_FILE_NOT_FOUND` o `ERROR_PATH_NOT_FOUND`; `solo_nombre_y_tamano` **solo** con `ERROR_SHARING_VIOLATION` o `ERROR_LOCK_VIOLATION`; **cualquier otro error, `distinto`**.
- Si `leer_tramo` falla: guardá `GetLastError()` enseguida. Si `largo_de` ahora da otro largo, `distinto`; si no, `solo_nombre_y_tamano` **solo** si el error era `ERROR_LOCK_VIOLATION`; si no, `distinto`.

## 2. Código de más

- `rutas_posibles`: el `existe` solo agrega la ruta y devuelve `true` (sacá la comparación con `kExtensionParte`: con `true` nunca se pregunta la de `.parte`).
- `comprobar`, búsqueda en la carpeta: sacá el `GetFileAttributesExW` previo. Para cada ruta, `comprobar_archivo` directamente: `coincide` → esa y se deja de buscar; `cortado` → se devuelve `cortado`; `solo_nombre_y_tamano` → se guarda la primera; lo demás → la siguiente. (El `if (!seguir())` antes de cada ruta queda.)

## 3. Comprobador: sin repetir lo que está en curso, y lo de abrir pasa delante

- `pedir`: además de mirar `pendientes_`, si `en_curso_` tiene el mismo `archivo`, la misma `ruta` y el mismo `para_abrir`, no hace nada. Al poner adelante un pedido `para_abrir`, `para_abrir_esperando_ = true`.
- `correr`, al sacar el primero de la cola (con el candado): `en_curso_ = pedido;` y `para_abrir_esperando_` = si queda en `pendientes_` alguno con `para_abrir`.
- El `seguir` que se le pasa a `comprobar` es `seguir_.load() && (pedido.para_abrir || !para_abrir_esperando_.load())`: una comprobación de fondo se corta cuando llega una para abrir.
- `comprobar` va dentro de `try { ... } catch (const std::exception&) { ... }`: si tira (por ejemplo, sin memoria para el bloque), el resultado es `solo_nombre_y_tamano` con `ruta = pedido.ruta` si `pedido.ruta` no está vacía, y `no_esta` con `ruta` vacía si está vacía; `sin_marca = false`.
- Después de comprobar (con el candado): `en_curso_.reset();`. Si el resultado es `cortado` y `seguir_` sigue en `true` (lo cortó uno de abrir), el pedido vuelve a `pendientes_` **justo detrás** de los `para_abrir` que estén adelante (insertalo en la primera posición cuyo pedido no es `para_abrir`). Si no es `cortado`, va a `listos_` como hoy, y fuera del candado se llama a `al_terminar_`.
- Cuando el hilo termina (cola vacía o `!seguir_`): con el candado, `corriendo_ = false`; y **después**, fuera del candado, una llamada más a `al_terminar_` si no está vacía (así el dueño se entera de que quedó sin trabajo).

## 4. Recordados

- `pisadas_por(vista)`: si `vista.fase == Fase::lista` y `vista.ruta` no está vacía, toda **otra** vista de `vistas_` (otro `archivo`) con `fase == Fase::lista`, la misma `ruta` y otra `huella` pasa a `fase = Fase::fallo`, `falla = Falla::cambio_en_la_carpeta`, `ruta` vacía, `sin_marca = false`, `sin_huella = false`. Devuelve los `archivo` de las que cambió (una ruta es de un solo archivo: si una bajada nueva o una comprobación quedó en esa ruta, la vieja ya no está ahí).
- En `anotar` y en `tomar` (casos `coincide` y `solo_nombre_y_tamano`), después de cada `poner(v)` con fase `lista`: para cada `archivo` de `pisadas_por(v)`, `olvidar_bajada(guardados, servidor, archivo)` cuenta para guardar (igual que las demás).
- `abrir`: después de elegir la vista y antes de pedir, `poner(vista_de(pedido, Fase::comprobando))` con el mismo pedido (así la tarjeta dice "Comprobando el archivo…" y no se puede tocar dos veces). Ojo: armá el pedido **antes** de llamar a `poner`, porque `elegida` apunta adentro de `vistas_`.
- `tomar`: lo que hoy va directo a `cambios.guardar` se junta en `guardar_pendiente_` (`guardar_pendiente_ = guardar_pendiente_ || lo_de_esta_vuelta`). Al final: `cambios.guardar = guardar_pendiente_ && !comprobador_.ocupado();` y si es `true`, `guardar_pendiente_ = false`. Así `programa.dat` se escribe una vez cuando el comprobador terminó, no una por archivo. `anotar` sigue devolviendo `guardar` enseguida.

## Qué no hacer

- No cambies nada más ni toques `bajados.h`.
- Sin `memcpy`/`strcpy`/`sprintf`/`new`/`delete`, sin comentarios, sin tabulaciones. Solo funciones de Windows que existen en XP.

## Prueba

`tests/prueba_bajados.cpp`: las de antes (el orden del comprobador ahora es: lo de abrir primero y después los demás en su orden) y las nuevas: sin permiso de lectura no es "trabado", comodines, un pedido en curso no se repite, abrir muestra "Comprobando", una bajada nueva en la misma ruta deja sin valor a la vieja, y se guarda una vez al terminar.
