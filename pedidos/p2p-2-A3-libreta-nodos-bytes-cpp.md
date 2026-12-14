# Pedido p2p-2-A3: `src/common/protocol/libreta_nodos_bytes.cpp` (archivo nuevo)

Lista de PC a PC, paso 2: pasar la libreta de nodos a bytes y leerla de vuelta (después se guarda en programa.dat; eso es de otro paso). Al leer, cada nodo vuelve a pasar todas las reglas de la libreta: un archivo tocado a mano no mete un nodo privado ni llena la libreta con una sola red.

Archivo nuevo: `src/common/protocol/libreta_nodos_bytes.cpp`, en `namespace ventrik::protocolo`. Empieza con `#include "common/protocol/libreta_nodos.h"`, después `#include "common/protocol/caminos.h"`, y solo los `#include <...>` de la biblioteca estándar que use (por ejemplo `<algorithm>`). Solo tiene `escribir_libreta` y `leer_libreta` (más una o dos funciones `static` si acortan): lo demás ya está en `libreta_nodos.cpp` (pedido p2p-2-A2). La cabecera ya existe y es esta:

```cpp
constexpr std::size_t kMaximoNodosEnLibreta = 256;
constexpr std::size_t kMaximoNodosEnEspera = 64;

struct Nodo {
  cifrado::Huella::Bytes id{};
  red::Direccion direccion;
  std::uint64_t visto = 0;
  std::uint8_t fallos = 0;
};

struct LibretaDeNodos {
  cifrado::Huella::Bytes propia{};
  std::vector<Nodo> activos;
  std::vector<Nodo> espera;
};

enum class Anotado : std::uint8_t { agregado, actualizado, en_espera, rechazado };

Anotado anotar_nodo(LibretaDeNodos& libreta, const cifrado::Huella::Bytes& id, const red::Direccion& direccion,
                    std::uint64_t ahora);
void escribir_libreta(Escritor& escritor, const LibretaDeNodos& libreta);
void leer_libreta(Lector& lector, LibretaDeNodos& libreta);
```

## Lo que se usa (ya existe; no escribir nada de esto)

- `anotar_nodo` (de `libreta_nodos.cpp`): rechaza la propia huella, direcciones no públicas, zona IPv6, puerto < 1024 y lo que pase los topes por red; si la cubeta está llena lo pone en espera. Devuelve `Anotado`.
- `src/common/cifrado/huella.h:18`: `using Bytes = std::array<std::uint8_t, 32>;`.
- `src/common/protocol/caminos.h`:
  - línea 92: `void escribir_direccion(Escritor& escritor, const red::Direccion& direccion);` (marca error en el escritor si la dirección tiene zona)
  - línea 93: `void leer_direccion(Lector& lector, red::Direccion& direccion);` (marca error en el lector si la familia no es 4 ni 6)
- `src/common/protocol/bytes.h`:
  - `Lector`: `std::uint16_t leer_u16()`, `std::uint64_t leer_u64()`, `gsl::span<const std::uint8_t> leer_bytes(std::size_t cantidad)` (si faltan bytes devuelve menos y deja el lector con error), `void marcar_error()`, `bool ok() const`.
  - `Escritor`: `void escribir_u16(std::uint16_t)`, `void escribir_u64(std::uint64_t)`, `void escribir_bytes(gsl::span<const std::uint8_t>)`, `void marcar_error()`.

## Formato (little-endian, campos fijos; lo escriben `escribir_*` de `Escritor`)

Dos listas seguidas, primero `activos` y después `espera`. Cada lista: `u16` cantidad y, por cada nodo, en orden: los 32 bytes de `id`, la dirección con `escribir_direccion`, y `visto` como `u64`. `fallos` no se guarda (al leer vuelve a 0).

## Qué hace cada función

**`escribir_libreta(escritor, libreta)`**: si `libreta.activos.size() > kMaximoNodosEnLibreta` o `libreta.espera.size() > kMaximoNodosEnEspera`, llama `escritor.marcar_error()` y no escribe nada. Si no, escribe `activos` y después `espera` con el formato de arriba (la cantidad con `static_cast<std::uint16_t>`).

**`leer_libreta(lector, libreta)`**: no toca `libreta.propia`. Empieza vaciando `activos` y `espera`. Para cada lista, primero `activos` con tope `kMaximoNodosEnLibreta` y después `espera` con tope `kMaximoNodosEnEspera`:
1. Lee la cantidad con `leer_u16`. Si es mayor que el tope, `lector.marcar_error()` y termina.
2. Por cada nodo: `leer_bytes(32)`; si vinieron menos de 32, `marcar_error()` y termina; si no, los copia al id con `std::copy`. Después `leer_direccion` y `leer_u64` para `visto`. Si `!lector.ok()`, termina.
3. Con el nodo entero leído, llama `anotar_nodo(libreta, id, direccion, visto)` y no mira lo que devuelve: un nodo que no pasa las reglas se descarta sin error y se sigue leyendo.
Al final, si `!lector.ok()`, vacía `activos` y `espera`. No pide que el lector esté terminado (en programa.dat vienen otras cosas después).

## Reglas del área (docs/invariantes.md)

- **UPnP con el relay activado:** con el relay activado no se abre UPnP. Leer y escribir la libreta no toca la red: no abre UPnP ni nada.
- **Las pruebas solo contactan 127.x:** en `ventrik_pruebas` la libreta arranca vacía, sin puertas de fábrica.
- **Con el relay en uso el servidor nunca es nodo:** nunca se da a sí mismo (lo rechaza `anotar_nodo`).
- **Lo que entra por libreta, cajón o enlace de entrada tiene que ser público:** al leer, todo pasa por `anotar_nodo`, que usa `ReglasDeEnlace{}`.
- **Un servidor es nodo solo con alcance sostenido** y **Una sola puerta es una sola fuente:** las deciden los pasos 3 y 5; leer no las debilita.
- **Una sola red no llena la libreta:** al leer valen los mismos topes por red.
- **La libreta guarda solo nodos públicos que contestaron directo:** un archivo cambiado a mano no mete nodos que no pasan.

## Reglas de código

- Sin comentarios. Nada de `// namespace` al cerrar.
- Prohibido `memcpy`, `strcpy`, `sprintf`, `new` y `delete`: `std::copy`, `std::vector`, `gsl::span`.
- Todo dato de afuera se lee con `Lector`, que valida cada largo; nunca copiar structs tal como están en memoria.
- Solo funciones de Windows que existan en XP (acá no hace falta ninguna).
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX.
- Lo más corto posible: una función `static` que escriba una lista y otra que la lea, usadas dos veces cada una. Menos de 60 líneas.

## Qué no hacer

- No tocar ningún otro archivo ni agregar funciones a la cabecera.
- Devolvé `src/common/protocol/libreta_nodos_bytes.cpp` entero.
