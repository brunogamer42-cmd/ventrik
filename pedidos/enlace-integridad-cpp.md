# Pedido: el enlace va solo a un Ventrik de igual o más integridad, y no quedan copias sueltas

Archivo: `src/client/ui/ventana.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Son tres cambios chicos y nada más.

`src/client/ui/ventana.h` ya declara, junto a `mostrar_el_otro`:

```cpp
bool tiene_igual_o_mas_integridad(DWORD proceso);
```

## Por qué

`mostrar_el_otro` busca con `FindWindowW(kClase, nullptr)` la ventana del Ventrik abierto y le manda el enlace por `WM_COPYDATA`. Cualquier programa puede registrar una ventana con esa clase. Si la ventana es de un proceso con menos integridad que el nuestro (por ejemplo, uno de integridad baja), no le tiene que llegar el enlace (es un secreto) ni el permiso de pasar al frente.

## Cambio 1: la función nueva

Definí `bool tiene_igual_o_mas_integridad(DWORD proceso)` en `namespace ventrik::ui` (fuera del `namespace {}`), por ejemplo justo antes de `void mostrar_el_otro(`. Para las manijas usá el mismo tipo que ya usa este archivo en `ser_el_unico`: `std::unique_ptr<std::remove_pointer_t<HANDLE>, decltype(&CloseHandle)>` (podés ponerle un alias en el `namespace {}` de arriba). Nada de `CloseHandle` a mano.

En el `namespace {}` de arriba del archivo:

- `constexpr DWORD kSoloConsultar = 0x1000;` (es `PROCESS_QUERY_LIMITED_INFORMATION`, que el SDK de la versión clásica para XP no define; usá siempre la constante).
- Una ayuda `std::optional<DWORD> integridad_de(HANDLE proceso)`:
  1. `OpenProcessToken(proceso, TOKEN_QUERY, &crudo)`; si falla, `std::nullopt`. El token va enseguida a la manija con cierre automático.
  2. `GetTokenInformation(token, TokenIntegrityLevel, nullptr, 0, &largo)` para saber el largo; si `largo < sizeof(TOKEN_MANDATORY_LABEL)`, `std::nullopt`.
  3. Búfer `std::vector<std::uint8_t> datos(largo)` y segunda llamada `GetTokenInformation(token, TokenIntegrityLevel, datos.data(), largo, &largo)`; si da 0, `std::nullopt`.
  4. `const PSID sid = reinterpret_cast<const TOKEN_MANDATORY_LABEL*>(datos.data())->Label.Sid;` Si `sid == nullptr`, `IsValidSid(sid) == FALSE` o `*GetSidSubAuthorityCount(sid) == 0`, `std::nullopt`.
  5. Devolvé `*GetSidSubAuthority(sid, *GetSidSubAuthorityCount(sid) - 1u)` (el último RID del SID).

La función nueva:

1. `const std::optional<DWORD> propia = integridad_de(GetCurrentProcess());` Si no hay valor (Windows XP no tiene niveles de integridad), devolvé `true`.
2. `OpenProcess(kSoloConsultar, FALSE, proceso)` a una manija con cierre automático; si es nula, `false`.
3. `const std::optional<DWORD> ajena = integridad_de(esa manija);` Devolvé `ajena && *ajena >= *propia`. Si no se pudo leer, `false`.

Solo funciones que existen en Windows XP (todas las de arriba existen). Agregá `#include <memory>` y `#include <type_traits>` si no están.

## Cambio 2: `mostrar_el_otro` no manda nada a un proceso que no pasa

Cambiá solo la condición del `if`:

```cpp
  if (otro != nullptr && GetWindowThreadProcessId(otro, &proceso) != 0 && tiene_igual_o_mas_integridad(proceso)) {
```

Si no pasa, no se manda nada: ni `WM_COPYDATA`, ni `AllowSetForegroundWindow`, ni el `PostMessageW`. El resto de la función queda igual.

## Cambio 3: el enlace rechazado no deja copias sueltas en memoria

Agregá `#include "common/cifrado/secreto.h"` (trae `ventrik::cifrado::borrar(gsl::span<std::uint8_t>)`, que pone en cero esos bytes) y `#include <utility>` si no está. En el `namespace {}` de arriba, una ayuda:

```cpp
void borrar_texto(std::string& texto) {
  if (!texto.empty()) {
    cifrado::borrar(gsl::span<std::uint8_t>(reinterpret_cast<std::uint8_t*>(&texto[0]), texto.size()));
  }
}
```

(si `cifrado::` no se resuelve desde `ventrik::ui`, usá `ventrik::cifrado::borrar`).

En `enlace_copiado`:

- `texto` deja de ser `const` (`std::string texto(desde, desde + copia.cbData);`).
- Si se rechaza (tiene un `'\0'` o `!es_utf8_valido(texto)`), `borrar_texto(texto);` y después `return std::nullopt;`.
- Si vale, `return std::move(texto);`.
- Los rechazos de antes de armar `texto` (marca, puntero nulo, largo) quedan igual.

En `Ventana::procesar`, `case WM_COPYDATA`: el enlace válido que se rechaza por llegar antes del segundo (el `return FALSE;` del final del caso, después del `if` de `ultimo_enlace_ms_`) se borra antes: `borrar_texto(*enlace);` y después `return FALSE;`. El resto del caso queda igual (el que entra sigue yendo movido a `al_recibir_enlace_`).

## Qué no hacer

- No cambies ninguna otra función, ni el orden de los casos del `switch`, ni `kClase`, ni los textos.
- No agregues comentarios.
- Nada de `memcpy`, `strcpy`, `sprintf`, `new`/`delete` ni `CloseHandle` a mano.
- No uses `PROCESS_QUERY_LIMITED_INFORMATION` por nombre, ni funciones que no existan en XP.

## Prueba

`tests/prueba_enlace_del_programa.cpp`, caso "El enlace se le pasa solo a un proceso de igual o más integridad": el propio proceso da `true`; el proceso 0 da `false`; un `cmd.exe` suspendido con el token propio bajado a integridad baja (S-1-16-4096) da `false`. Además tienen que seguir pasando los casos de enlaces que ya estaban.
