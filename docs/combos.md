# Código con los combos de OmniRoute (método desde el 2026-11-04)

Adaptación a Ventrik del método de `C:\Users\bruno\Desktop\Carpeta Random\tokensaver\tokensaver\docs\flujo-combos-omniroute.md` (leer de ahí solo la sección que haga falta). Claude escribe el pedido y la prueba; los combos escriben el código; la PC compila las dos versiones y prueba; Claude revisa el candidato entero y lo pasa a `src/` con `promover.py`. Un error de la revisión se vuelve una prueba que falla y otra corrida.

## Piezas

| Pieza | Qué hace |
|---|---|
| `tools/combo_cycle.py` | generador → auditor → refinador → verificación; si falla, el código y el error vuelven al generador con un combo de un nivel más (T2, T3, T4), hasta 3 vueltas. |
| `tools/combo_verificar.py` | La verificación: estilo de lo nuevo (sin comentarios, sin `memcpy`/`strcpy`/`sprintf`/`new`/`delete`, sin tabulaciones), compilar con cmake la moderna y la clásica y correr `ventrik_pruebas.exe --test-case=FILTRO` en las dos, con el candidato puesto en su lugar y el original devuelto al terminar. |
| `tools/promover.py` | Única vía a `src/`: reverifica igual, deja el candidato (copia atómica, SHA-256) y lo anota en `build/combo_runs/promociones.jsonl`. |
| `tools/combo_niveles.py`, `tools/combo_pc.py` | Combo de cada etapa según la vuelta, y desvío a `combo/T1` (el modelo local) de lo que entra en 4.096 tokens. Iguales a los originales. |
| `tools/hooks/guardia_codigo.py` | Hook que no deja a Claude escribir a mano en `src/` ni en `build/combo_runs/` (también en las otras copias: la principal y las de `.claude/worktrees`). Se activa en `.claude/settings.json`, con un `deny` de `Edit(src/**)` y `Edit(build/combo_runs/**)`, cuando el dueño dé el visto bueno. |

## Una corrida

1. **Pedido** en `pedidos/X.md`: archivo, firmas exactas, comportamiento, bordes, caminos de falla y qué no hacer.
2. **Prueba de aceptación** en `tests/prueba_X.cpp` (la escribe Claude; un archivo nuevo va también en la lista de `ventrik_pruebas` de `CMakeLists.txt`, y un archivo nuevo de `src/` en la lista de su biblioteca).
3. Correr:

```
python tools/combo_cycle.py --pedido pedidos/X.md --salida src/carpeta/archivo.cpp --prueba "Nombre de la prueba*,*otra*" --contexto tests/prueba_X.cpp src/carpeta/archivo.h
```

- Si `--salida` ya existe, va solo como contexto, marcado como el archivo a devolver entero.
- `--prueba` es el filtro de doctest (comas separan filtros; un nombre con coma se pide con `*`). Si no coincide ninguna prueba, no pasa.
- `--versiones moderna` prueba una sola; `--objetivo ventrik_pruebas` compila solo eso (sin la opción se compila todo, para que un archivo recortado no pase).
- Queda todo en `build/combo_runs/<AAAAMMDD-HHMMSS>/`: `manifest.json` (combo, modelo y proveedor reales de cada etapa, tiempos y tokens), los prompts, las respuestas, el candidato y `verificacion.log` de cada vuelta. Los errores de los proveedores van a `build/combo_runs/errores_proveedor.log`: son para el dueño, Claude no los lee.
4. **Revisión de Claude:** el candidato entero y su diferencia con el original (`git diff --no-index src/... build/combo_runs/<id>/cicloN/archivo`). Si algo está mal: borrador + pedido corto de corrección (sección 5.2 del documento original), con el borrador en `pedidos/`.
5. `python tools/promover.py --corrida <id>` y después `tools\check.ps1` y el commit del paso.

## Qué se manda a los combos

El dueño autorizó el 2026-11-04 mandar el código, los pedidos y las pruebas de Ventrik, porque es de código abierto y está en GitHub. `combo_cycle.py` acepta como contexto solo archivos que están en git o nuevos en `pedidos/` y `tests/`, y rechaza `build/` (con `build\servidor_de_prueba`), `.claude/`, las extensiones de datos (bases, claves, `.vkid`, `.vkservidor`, registros, respaldos) y cualquier archivo con una clave privada. La ruta de la carpeta del proyecto se reemplaza por `.` en lo que se manda.

## Cuidados

- La corrida tarda minutos (la primera prueba, el 2026-11-04: 336 s, de ellos 116 s de compilar y probar las dos versiones): correrla siempre en segundo plano. Una copia nueva (worktree) compila desde cero en unos 23 minutos la primera vez.
- Si el proceso muere, mueren con él cmake, MSBuild y cl (Job Object); si se vence el tiempo, se corta todo el árbol de procesos.
- Un archivo que no forma parte de `ventrik_pruebas` no se puede verificar: si `ventrik_pruebas.exe` no se vuelve a enlazar con el candidato puesto, no pasa. Los tres `main.cpp` son la excepción (desde el 2026-11-09): se exige que se vuelva a enlazar su `.exe` (`ventrik_servidor.exe`, `ventrik.exe` o `ventrik_relay.exe`) y la prueba que se pide tiene que lanzar ese `.exe` de verdad (como `tests/servidor_externo.h`).
- El guardia es una guarda, no una caja: no ve lo que hace por dentro un script propio de Python.
- Una corrida o una promoción a la vez por carpeta (candado en `build/combo_runs/en_uso.lock`): las dos compilan en `build/moderna` y `build/clasica`. Tampoco correr `check.ps1` mientras tanto.
- Mientras se verifica, el candidato está de verdad en `src/`. Si el proceso se corta, el original vuelve solo en la próxima corrida o promoción (`build/combo_runs/restaurar.json`).
- Archivos chicos: un archivo de miles de líneas no vuelve entero. Lo nuevo va en archivos nuevos y chicos.
- Con archivos de 100 KB o más (servidor.cpp, programa.cpp) el refinador puede devolver solo un pedazo: correr con `--sin-refinador`, o hacer la segunda corrida con el borrador que dejó el generador (el bloque de código de `cicloN/generador_respuesta.txt`). Pasó el 2026-11-08 con servidor.cpp.
- Un archivo nuevo de `src/` entra como contexto recién cuando está en git: `git add` (sin commit) antes de la corrida que lo usa.
- Si el enlace incremental se daña (C1001, LNK1000), la verificación borra `.iobj`, `.ipdb` y los `.exe` y compila otra vez.
