# Pedido: abrir un archivo bajado en otro hilo, con COM de un hilo

Archivo: `src/client/descargas.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. `descargas.h` ya declara `bool en_otro_hilo_con_com(std::function<void()> tarea);`.

## Por qué

Al tocar "Abrir igual" en un programa bajado, el programa llama a `abrir_archivo` desde el hilo de la ventana. `ShellExecuteExW` con un archivo con la marca de internet muestra el aviso de Windows (SmartScreen en Windows 10, el aviso de seguridad en XP) y no vuelve hasta que se contesta. Medido en Windows 10:

- El hilo de la ventana ya tiene COM multihilo (lo pone el código de los avisos de Windows al arrancar), así que el `CoInitializeEx` de un hilo de `ConCom` falla con `RPC_E_CHANGED_MODE` y `ShellExecuteExW` corre en multihilo: el hilo queda en `WaitForSingleObject` (dentro de `shcore`) sin atender mensajes, Windows marca la ventana "no responde" a los 5 s y el propio aviso de Windows queda trabado porque su dueño es esa ventana. No vuelve nunca.
- Con COM de un hilo funciona, pero el hilo de la ventana queda adentro de `ShellExecuteExW` todo el tiempo que el aviso está abierto: Ventrik no dibuja (en XP "se congela un rato y vuelve").

Arreglo: `ShellExecuteExW` va en un hilo nuevo y corto, con su propio COM de un hilo, y `abrir_archivo` vuelve enseguida. La ventana sigue dibujando y atendiendo mensajes, y el aviso de Windows sigue teniendo de dueña a la ventana de Ventrik (queda encima de ella).

## Cambio 1: includes

Agregá `#include <system_error>` y `#include <thread>` junto a `#include <string>` (en orden alfabético: `<string>`, `<system_error>`, `<thread>`).

## Cambio 2: en_otro_hilo_con_com

Definila dentro de `namespace ventrik::cliente` (fuera del namespace sin nombre), justo antes de `bool abrir_archivo`:

- Si `tarea` está vacía, devuelve `false` sin crear ningún hilo.
- Crea un `std::thread` que: baja su propia prioridad con `SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL)`, crea un `const ConCom com;` (el que ya existe en el namespace sin nombre) y llama a `tarea()`. La tarea entra al hilo con `std::move` (captura `[tarea = std::move(tarea)]`).
- Lo suelta con `.detach()` y devuelve `true`.
- Si crear el hilo tira `std::system_error`, lo atrapa y devuelve `false`.

## Cambio 3: abrir_archivo usa en_otro_hilo_con_com

`abrir_archivo` queda así: devuelve `en_otro_hilo_con_com(...)` con una lambda que captura `ventana` y una **copia** de `ruta` (`[ventana, ruta]`), y que adentro arma el mismo `SHELLEXECUTEINFOW` de hoy (mismos campos y valores: `cbSize`, `fMask = SEE_MASK_NOASYNC`, `hwnd`, `lpVerb = nullptr`, `lpFile = ruta.c_str()`, `nShow = SW_SHOWNORMAL`) y llama a `ShellExecuteExW(&info);` (su resultado no se usa). Se saca el `const ConCom com;` que hoy está al principio de `abrir_archivo`: el COM lo pone `en_otro_hilo_con_com`.

## Qué no hacer

- No cambies `ConCom`, `mostrar_en_carpeta`, `marcar_de_internet` ni ninguna otra función.
- No esperes al hilo (nada de `join`) ni lo guardes: tiene que volver enseguida.
- Sin comentarios, sin `memcpy`/`strcpy`/`sprintf`/`new`/`delete`, sin tabulaciones.

## Prueba

`tests/prueba_descargas.cpp`, "Abrir un archivo no frena al que lo pide*": desde un hilo con COM multihilo, `en_otro_hilo_con_com` vuelve en menos de 2 s mientras la tarea sigue esperando, la tarea corre en otro hilo, con COM de un hilo ya puesto (`CoInitializeEx` de un hilo adentro da `S_FALSE`) y con prioridad `THREAD_PRIORITY_BELOW_NORMAL`, y con una tarea vacía devuelve `false`.
