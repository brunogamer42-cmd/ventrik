# 67-12: lanzar el servidor leyendo su salida, y el firewall desde el programa (src/client/mis_servidores.cpp)

Devolvé `src/client/mis_servidores.cpp` entero. Lo que no se nombra acá queda igual, letra por letra. El .h ya está hecho (ver contexto): `lanzar` igual que hoy, `lanzar_con_salida`, `esperar`, `leer_byte`, `terminar`, la privada `static abrir(exe, argumentos, entrada, carpeta, bool leer_salida)`, los constructores privados `ProcesoDelServidor(HANDLE)` y `ProcesoDelServidor(HANDLE proceso, HANDLE salida)` (este último acepta `salida == nullptr`), y las libres `firewall_del_servidor`, `pedir_firewall` y `puerto_libre`.

## `abrir`, `lanzar` y `lanzar_con_salida`
El cuerpo de hoy de `lanzar` pasa a ser el de `ProcesoDelServidor::abrir(exe, argumentos, entrada, carpeta, leer_salida)`, con estos cambios:
1. Después de cerrar `escribir` (la entrada ya escrita), `HANDLE salida_leer = nullptr; HANDLE salida_escribir = nullptr;`; si `leer_salida` y `CreatePipe(&salida_leer, &salida_escribir, nullptr, 0) == 0`, se cierra `leer` y se devuelve `std::nullopt`.
2. `inicio.inicio.hStdOutput = salida_escribir;` junto a `hStdInput`.
3. La lista de manijas pasa a ser un arreglo: `HANDLE manijas[2] = {leer, salida_escribir};` y `const DWORD cuantas = leer_salida ? 2 : 1;`. En `UpdateProcThreadAttribute` se pasa `manijas` con `sizeof(HANDLE) * cuantas`.
4. `heredable`: `leer` como hoy y, si `leer_salida`, también `salida_escribir` (las dos con `SetHandleInformation(..., HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT)`); es verdadero solo si todas las que corresponden se marcaron. Al final del bloque del candado, las dos vuelven a no heredables (la de salida solo si existe).
5. Después del bloque se cierran `leer` y `salida_escribir` (con el `cerrar` de siempre, que ya ignora nullptr). Si `!lanzado`, también `salida_leer`, y se devuelve `std::nullopt`.
6. Al final: `return ProcesoDelServidor(info.hProcess, salida_leer);`.

Después:
- `lanzar(exe, argumentos, entrada, carpeta)`: `return abrir(exe, argumentos, entrada, carpeta, false);`
- `lanzar_con_salida(exe, argumentos, entrada)`: `return abrir(exe, argumentos, entrada, {}, true);`

## Métodos nuevos (después de `salida()`)
- `esperar(plazo)`: `WaitForSingleObject(proceso_.get(), static_cast<DWORD>(plazo.count()))` y devuelve `salida()`.
- `leer_byte()`: si `!salida_` → `std::nullopt`. Si no, `std::uint8_t byte = 0; DWORD leidos = 0;` y `ReadFile(salida_.get(), &byte, 1, &leidos, nullptr)`; si falla o `leidos != 1` → `std::nullopt`; si no, `byte`.
- `terminar()`: `TerminateProcess(proceso_.get(), static_cast<UINT>(protocolo::SalidaServidor::error))` y después `WaitForSingleObject(proceso_.get(), 5000)`.

## Funciones libres nuevas (después de `pide_arranque`)
- `firewall_del_servidor(puerto, publicas)`: `return servidor::reglas_puestas(servidor::reglas_de_firewall(puerto, publicas, true), exe_del_servidor());`
- `pedir_firewall(puerto, publicas)`: `return ProcesoDelServidor::lanzar(exe_del_servidor(), {publicas ? L"--firewall-publicas" : L"--firewall", std::to_wstring(puerto)}, {});`
- `puerto_libre(puerto)`: si `puerto == 0` → `false`. Si no, `red::Direccion donde; donde.puerto = puerto;` y devuelve `red::escuchar(donde).valido() && red::abrir_udp(donde).valido()`.

## Reglas
Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete. Solo funciones de Windows que existen en XP (las de arriba existen). No cambies otras funciones.

## Prueba
`tests/prueba_hostear_red.cpp`: «Lanzar el servidor*». Y en `tests/prueba_hostear.cpp`, «ventrik_servidor.exe crea por el caño*» tiene que seguir pasando.
