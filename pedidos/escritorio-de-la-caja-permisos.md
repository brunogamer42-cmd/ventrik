# Pedido de corrección: permisos de la estación de la caja

Archivo: `src/common/antivirus/escritorio_de_la_caja.h` (está entero en el contexto; es el borrador que ya anda). Devolvelo **entero**, igual salvo estas correcciones. C++17, compila con VS 2022 x64 y con VS 2017 v141_xp (Win32, SDK 7.1A), /W4 /WX.

## Por qué

Medido en Windows 10: `CreateWindowStationW(nullptr, ...)` devuelve **la misma estación a todo el inicio de sesión**, y si ya existía (la crean también Chrome, Discord y WebView2) Windows ignora el descriptor que se le pasa y **no** pone `ERROR_ALREADY_EXISTS` (`GetLastError()` da 0). Esa estación ajena no tiene permiso para Todos (WD), y la de AppContainer (AC) tiene solo 0x20327. En Windows XP, sin el permiso para Todos, la caja vuelve a morir con 0xC0000142. Además, `GA` para Todos y AC deja al programa de la caja cambiar el DACL o el dueño de la estación.

## Correcciones (y nada más)

1. Sumá `#include <aclapi.h>` después de `#include <windows.h>` (antes de `<sddl.h>`).
2. En el SDDL de la estación, las ACE de WD y de AC pasan de `GA` a `0x2037f`: queda `L"D:(A;;0x2037f;;;WD)(A;;GA;;;SY)"` + (`con_contenedores` ? `L"(A;;0x2037f;;;AC)"` : `L""`) + la etiqueta igual que ahora. El SDDL del escritorio no cambia.
3. `CreateWindowStationW(nullptr, 0, WINSTA_ALL_ACCESS | READ_CONTROL | WRITE_DAC, &atributos)` (antes pedía solo `WINSTA_ALL_ACCESS`).
4. Justo después de comprobar que `estacion_` no es `nullptr` (y antes de pedir su nombre), **siempre** (sea nueva o ajena) asegurá los permisos de la estación:
   - `GetSecurityInfo(estacion_, SE_WINDOW_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &dacl, nullptr, &descriptor_actual)`; si no da `ERROR_SUCCESS`, salir.
   - SID de Todos: `BYTE todos[] = {1, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0};` (S-1-1-0). SID de "ALL APPLICATION PACKAGES": `BYTE paquetes[] = {1, 2, 0, 0, 0, 0, 0, 15, 2, 0, 0, 0, 1, 0, 0, 0};` (S-1-15-2-1). No uses `WinBuiltinAnyPackageSid` (no existe en el SDK 7.1A) ni `ConvertStringSidToSidW`.
   - `std::array<EXPLICIT_ACCESSW, 2> entradas{};` La 0 para `todos` y, si `con_contenedores`, la 1 para `paquetes`; en cada una: `grfAccessPermissions = 0x2037F`, `grfAccessMode = GRANT_ACCESS`, `grfInheritance = NO_INHERITANCE`, `Trustee.TrusteeForm = TRUSTEE_IS_SID`, `Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP`, `Trustee.ptstrName = reinterpret_cast<LPWSTR>(sid)`. Cantidad: `con_contenedores ? 2 : 1`.
   - `PACL nueva = nullptr;` `const bool bien = SetEntriesInAclW(cantidad, entradas.data(), dacl, &nueva) == ERROR_SUCCESS && SetSecurityInfo(estacion_, SE_WINDOW_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, nueva, nullptr) == ERROR_SUCCESS;`
   - `LocalFree(nueva)` si no es `nullptr` y `LocalFree(descriptor_actual)`, siempre. Si `!bien`, salir.
   - `GRANT_ACCESS` suma a lo que ya haya para ese SID; no saca nada de lo que tenga la estación para otros.
   - Todo esto pasa con el `CandadoDeProcesos` ya tomado (no cambies eso).

## Qué no hacer

- No cambies la interfaz pública, el orden del resto de los pasos, el escritorio ni el destructor.
- No toques la etiqueta de integridad de una estación ajena (solo va en el descriptor de una nueva, como ahora).
- Sin comentarios, sin `memcpy`/`strcpy`/`sprintf`/`new`/`delete`, sin tabulaciones.

## Pruebas

`tests/prueba_escritorio_de_la_caja.cpp` (en el contexto): "el escritorio de la caja va en una estacion*" y "si la estacion sin nombre ya existe*" miran que Todos (y AC desde Windows 8) tengan `WINSTA_ALL_ACCESS` y no `WRITE_DAC`, `WRITE_OWNER`, `DELETE` ni `GENERIC_ALL`; las otras de la caja tienen que seguir pasando.
