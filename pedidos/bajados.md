# Pedido: comprobar los archivos ya bajados (bajados.cpp)

Archivo nuevo: `src/client/bajados.cpp`. Implementa todo lo que declara `src/client/bajados.h` (en el contexto, junto con `guardados.h`, `motor_de_archivos.h`, `descargas.h` y `common/archivos.h`).

## Por qué

Ventrik recuerda en `programa.dat` los archivos que bajó (`BajadaRecordada`). Al volver a entrar a un servidor, la tarjeta de un archivo ya bajado se muestra como "descargado" solo si la huella SHA-256 del archivo de la carpeta coincide con la que da el servidor. Antes de abrirlo se vuelve a comprobar. Si el archivo no se puede leer (otro programa lo tiene trabado), como último recurso se acepta por nombre y tamaño, con aviso. Leer y sumar archivos de hasta 2 GiB no puede trabar la ventana: va en un hilo aparte, de baja prioridad, que vive solo mientras tiene trabajo. Lo que se lee del disco no se interpreta: solo se suma.

## Includes

`<algorithm>`, `<system_error>`, `<utility>`; `struct IUnknown;` y después `<windows.h>` (como en `hilo_de_archivos.cpp`); `"client/bajados.h"`, `"client/descargas.h"`, `"common/antivirus/caja.h"` (por `antivirus::Manija`, el `unique_ptr` que cierra un `HANDLE`), `"common/archivos.h"` (`SumaSha256`, `leer_tramo`, `largo_de`) y `"common/utf.h"` (`a_utf8`, `a_utf16`). Todo dentro de `namespace ventrik::cliente`.

## comprobar_archivo(ruta, tamano, huella, seguir)

1. Atributos y tamaño con `GetFileAttributesExW(ruta, GetFileExInfoStandard, ...)`. Si falla y `GetLastError()` no es `ERROR_FILE_NOT_FOUND` ni `ERROR_PATH_NOT_FOUND`, probá con `FindFirstFileW(ruta)` (y `FindClose`), que lee la entrada de la carpeta aunque otro programa tenga el archivo abierto sin compartir; si eso también falla, `no_esta`. Si es una carpeta (`FILE_ATTRIBUTE_DIRECTORY`), `no_esta`. Si el tamaño (alto y bajo) no es `tamano`, `distinto`.
2. `CreateFileW(ruta, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr)`. Si falla: `no_esta` si `GetLastError()` es `ERROR_FILE_NOT_FOUND` o `ERROR_PATH_NOT_FOUND`; si no (por ejemplo `ERROR_SHARING_VIOLATION`, `ERROR_ACCESS_DENIED`), `solo_nombre_y_tamano`. La manija va en un `antivirus::Manija`.
3. `largo_de` de la manija: si no hay, `solo_nombre_y_tamano`; si no es `tamano`, `distinto`.
4. Un `std::vector<std::uint8_t>` de `std::min<std::uint64_t>(tamano, kBytesDeLectura)` bytes (pedido una sola vez) y un `SumaSha256`. Desde 0 hasta `tamano`, de a un bloque: **antes** de cada lectura, si `!seguir()`, devolvé `cortado`; leé con `leer_tramo(manija, desde, gsl::span(...)(bloque.data(), n))` (`n` = lo que falta, como mucho el bloque) y sumá esos `n` bytes. Si `leer_tramo` falla: si `largo_de` ahora da otro largo, `distinto`; si no, `solo_nombre_y_tamano` (un pedazo trabado con `LockFileEx`).
5. Al final, si `largo_de` cambió, `distinto`. Si no, `coincide` si `suma.terminar() == huella`, `distinto` si no.

## rutas_posibles(carpeta, nombre)

Los nombres que usaría una bajada de ese archivo en esa carpeta, en el mismo orden en que los prueba `ruta_para_guardar` (`descargas.h`): `carpeta\nombre`, `carpeta\base (2).ext`, … `(99)`. Se sacan llamando a `ruta_para_guardar(carpeta, nombre, existe)` con un `existe` que agrega cada ruta que le preguntan a la lista y devuelve `true` (así las prueba todas). Si la ruta preguntada es la anterior más `kExtensionParte`, no se agrega. Si el nombre no sirve, la lista queda vacía.

## tiene_marca_de_internet(ruta)

`GetFileAttributesW((ruta + L":Zone.Identifier").c_str()) != INVALID_FILE_ATTRIBUTES`.

## comprobar(pedido, seguir)

Devuelve un `ResultadoDeComprobacion` con `pedido` copiado.

- Si `pedido.ruta` no está vacía: `resultado = comprobar_archivo(pedido.ruta, pedido.tamano, pedido.huella, seguir)` y `ruta = pedido.ruta` (siempre, aunque no coincida).
- Si está vacía, se busca en `pedido.carpeta`: para cada ruta de `rutas_posibles(pedido.carpeta, pedido.nombre)`, en orden: si `!seguir()`, el resultado es `cortado` y se devuelve. Se saltean las que `GetFileAttributesExW` no encuentra, las carpetas y las de otro tamaño. Con las demás, `comprobar_archivo`: con `coincide`, el resultado es `coincide` con esa ruta y se deja de buscar; con `cortado`, se devuelve `cortado`; con `solo_nombre_y_tamano`, se guarda la **primera** así. Si ninguna coincidió y hubo una `solo_nombre_y_tamano`, el resultado es `solo_nombre_y_tamano` con esa ruta. Si no, `no_esta` con `ruta` vacía.
- Con `coincide` o `solo_nombre_y_tamano`, `sin_marca = !tiene_marca_de_internet(ruta)`. Con lo demás, `sin_marca = false`.

## al_abrir(resultado)

`coincide` → `abrir`. `solo_nombre_y_tamano` → `abrir` si `resultado.pedido.sin_huella_aceptado`, si no `preguntar_sin_huella`. Lo demás → `avisar_cambio`.

## Comprobador

- Constructor: guarda `al_terminar`. No crea ningún hilo.
- `pedir(pedido)`: con el candado: si ya hay en `pendientes_` uno con el mismo `archivo`, la misma `ruta` y el mismo `para_abrir`, no hace nada más. Si no, lo pone **adelante** si `para_abrir` y atrás si no, y si `corriendo_` era `false` lo pone en `true` y hay que arrancar. Fuera del candado, si hay que arrancar: si `hilo_` es joinable, `join()`; después `hilo_ = std::thread([this] { correr(); })`. Si eso tira `std::system_error`, con el candado: `corriendo_ = false` y `pendientes_.clear()`.
- `correr()`: `SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL)`. Vuelta: con el candado, si `!seguir_` o `pendientes_` está vacía, `corriendo_ = false` y termina; si no, saca el primero. Fuera del candado: `comprobar(pedido, [this] { return seguir_.load(); })`. Si el resultado no es `cortado`: con el candado lo agrega a `listos_`, y después (fuera del candado) llama a `al_terminar_` si no está vacía.
- `tomar()`: con el candado, devuelve `listos_` y lo deja vacío (`std::exchange`).
- `ocupado()`: con el candado, `corriendo_`.
- Destructor: `seguir_ = false` y `join()` si es joinable.

## Recordados

Una ayuda, en el namespace sin nombre: `VistaDeArchivo vista_de(const PedidoDeComprobacion& pedido, Fase fase)`, con `archivo = pedido.archivo`, `nombre`, `tamano`, `hecho = tamano`, `huella` y `fase`; lo demás de fábrica.

- Constructor: `comprobador_(std::move(al_terminar))`.
- `poner(vista)`: si en `vistas_` hay una con el mismo `archivo`, la reemplaza; si no, la agrega al final.
- `comprobar(adjunto, guardados, servidor, carpeta)`: arma un pedido con `adjunto.id`, `adjunto.nombre`, `adjunto.tamano`, `adjunto.huella` y `carpeta`. Si `bajada_de(guardados, servidor, adjunto.id)` existe y su `huella` y su `tamano` son los del adjunto: `pedido.ruta = a_utf16(bajada->ruta)` y `poner(vista_de(pedido, Fase::comprobando))`. Después `comprobador_.pedir(pedido)`. Devuelve `true` si puso la vista.
- `abrir(ruta, sin_huella_aceptado, del_motor)`: busca la vista mostrada con esa ruta: primero en `vistas_`, después (la **última**) en `del_motor`; en los dos casos tiene que ser `!subida`, `fase == Fase::lista`, con `archivo` y con `huella != protocolo::HuellaArchivo{}`. Si no hay, devuelve `false` sin pedir nada. Si hay, pide `{*archivo, nombre, tamano, huella, ruta, {}, true, sin_huella_aceptado}` y devuelve `true`.
- `anotar(del_motor, guardados, servidor)`: un `std::vector<std::uint32_t> siguen`. Para cada vista de `del_motor` que sea `!subida`, `fase == Fase::lista`, con `archivo`, `ruta` no vacía y `huella` distinta de cero: agrega su `id` a `siguen`; si el `id` ya estaba en `anotadas_`, sigue con la próxima; si no, `poner(vista)`, `vistas = true` y `guardar = recordar_bajada(guardados, servidor, b) || guardar`, con `b.archivo = *archivo`, `b.tamano`, `b.huella` y `b.ruta = a_utf8(ruta)`. Al final `anotadas_ = std::move(siguen)`.
- `tomar(guardados, servidor)`: para cada resultado de `comprobador_.tomar()`:
  - `cortado`: se ignora.
  - Si **no** es `para_abrir` y en `vistas_` hay una del mismo `archivo` cuya fase no es `Fase::comprobando`, se ignora (llegó después una bajada nueva o una comprobación más fresca).
  - `v = vista_de(r.pedido, Fase::lista)`. Con `coincide`: `v.ruta = r.ruta`, `v.sin_marca = r.sin_marca`, `poner(v)` y `guardar = recordar_bajada(...) || guardar` (con `archivo`, `tamano`, `huella` del pedido y `ruta = a_utf8(r.ruta)`). Con `solo_nombre_y_tamano`: lo mismo pero con `v.sin_huella = true` y **sin** recordar. Con `distinto` o `no_esta`: si `r.pedido.ruta` no estaba vacía, `v.fase = Fase::fallo`, `v.falla = Falla::cambio_en_la_carpeta` (distinto) o `Falla::no_esta_en_la_carpeta` (no_esta) y `poner(v)`; si estaba vacía, se saca de `vistas_` la del mismo `archivo` si hay. En los dos casos `guardar = olvidar_bajada(guardados, servidor, r.pedido.archivo) || guardar`.
  - `vistas = true`, y si es `para_abrir`, el resultado va a `para_abrir`.

## Qué no hacer

- Sobre lo leído del disco: sin `memcpy`/`strcpy`/`sprintf`/`new`/`delete`; `std::vector`, `gsl::span` y `antivirus::Manija`.
- No abras el archivo con permiso de escritura ni lo cambies: solo se lee.
- No pidas ni sueltes memoria en cada bloque: un solo vector por archivo.
- Sin comentarios, sin tabulaciones. Solo funciones de Windows que existen en XP.

## Prueba

`tests/prueba_bajados.cpp`: la huella coincide, cambió, otro tamaño, no está, es una carpeta, archivo trabado entero o en un pedazo (nombre y tamaño), cortado; los nombres posibles y su orden comparados con `ruta_para_guardar`; la marca de internet; la búsqueda en la carpeta (acepta solo con la huella, la primera trabada como último recurso); `al_abrir`; el hilo (otro hilo, baja prioridad, lo de abrir primero, sin repetir pedidos, se corta al destruirlo); y `Recordados` de punta a punta (anotar, volver a entrar, archivo cambiado o borrado, sin registro pero en la carpeta, abrir y comprobar de nuevo, y un resultado viejo que no pisa una bajada nueva).
