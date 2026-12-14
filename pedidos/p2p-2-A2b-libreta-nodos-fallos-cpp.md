# Pedido p2p-2-A2b: `src/common/protocol/libreta_nodos_fallos.cpp` (archivo nuevo)

Lista de PC a PC, paso 2: la libreta de nodos estilo Kademlia, en memoria; esta parte cuenta los fallos y arma la lista de los más cercanos. Sin red, sin hilos, sin archivos, sin reloj.

Archivo nuevo: `src/common/protocol/libreta_nodos_fallos.cpp`, en `namespace ventrik::protocolo`. Define SOLO `anotar_fallo` y `nodos_mas_cercanos`. `cubeta_de`, `red_del_nodo` y `anotar_nodo` están en `libreta_nodos.cpp` (pedido p2p-2-A2): no escribirlas, pero sí se puede llamar a `cubeta_de`, que está declarada en la cabecera. Empieza con `#include "common/protocol/libreta_nodos.h"` y solo los `#include <...>` de la biblioteca estándar que use (por ejemplo `<algorithm>`). Si necesita ayudantes (buscar un nodo por id, comparar distancia XOR), van en su propio namespace anónimo dentro de `ventrik::protocolo`. La cabecera (pedido p2p-2-A1) ya existe y es esta:

```cpp
constexpr std::size_t kNodosPorCubeta = 8;
constexpr std::size_t kEsperaPorCubeta = 2;
constexpr std::size_t kNodosDeUnaRedPorCubeta = 2;
constexpr std::size_t kNodosDeUnaRedEnLibreta = 8;
constexpr std::size_t kMaximoNodosEnLibreta = 256;
constexpr std::size_t kMaximoNodosEnEspera = 64;
constexpr std::uint8_t kFallosParaSacarNodo = 3;
constexpr std::size_t kCubetaPropia = 256;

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

std::size_t cubeta_de(const cifrado::Huella::Bytes& propia, const cifrado::Huella::Bytes& id);
red::ClaveDeIp red_del_nodo(const red::Direccion& direccion);
Anotado anotar_nodo(LibretaDeNodos& libreta, const cifrado::Huella::Bytes& id, const red::Direccion& direccion,
                    std::uint64_t ahora);
void anotar_fallo(LibretaDeNodos& libreta, const cifrado::Huella::Bytes& id);
std::vector<Nodo> nodos_mas_cercanos(const LibretaDeNodos& libreta, const cifrado::Huella::Bytes& id,
                                     std::size_t cuantos);
void escribir_libreta(Escritor& escritor, const LibretaDeNodos& libreta);
void leer_libreta(Lector& lector, LibretaDeNodos& libreta);
```

## Qué hace cada función

**`anotar_fallo(libreta, id)`**: el nodo no contestó.
1. Si `id` está en `espera`, lo borra de `espera` y vuelve.
2. Si no está en `activos`, vuelve.
3. Le suma 1 a `fallos` si es menor que 255. Si `fallos < kFallosParaSacarNodo`, vuelve.
4. Busca en `espera` el último (el más nuevo) con `cubeta_de(libreta.propia, n.id) == cubeta_de(libreta.propia, id)`. Si no hay ninguno, vuelve: el que falla se queda (si la PC se quedó sin internet, la libreta no se vacía).
5. Si hay: copia ese nodo, lo borra de `espera`, borra al que falló de `activos` y agrega la copia al final de `activos`. Cuidado con los iteradores después de cada `erase` (usar índices o buscar de nuevo).

**`nodos_mas_cercanos(libreta, id, cuantos)`**: copia `activos`, los ordena por distancia XOR a `id` (comparando byte a byte, del 0 al 31, `a.id[i] ^ id[i]` contra `b.id[i] ^ id[i]`; el primero distinto decide, menor primero) y, si quedaron más de `cuantos`, achica a `cuantos`. Devuelve la copia. `cuantos == 0` da vacío.

## Reglas del área (docs/invariantes.md)

- **Un nodo viejo que contesta no se cambia por uno nuevo:** el viejo sale solo con `kFallosParaSacarNodo` fallos seguidos y un reemplazo en espera de su cubeta; sin reemplazo se queda (si la PC se queda sin internet, la libreta no se vacía). El nuevo nunca saca a un activo que contesta.
- **UPnP con el relay activado:** la libreta no toca la red: no abre UPnP ni nada.
- **Las pruebas solo contactan 127.x:** la libreta arranca vacía, sin puertas de fábrica.

## Reglas de código

- Sin comentarios. Nada de `// namespace` al cerrar.
- Prohibido `memcpy`, `strcpy`, `sprintf`, `new` y `delete`: `std::vector`, `std::array`, algoritmos de `<algorithm>`.
- Solo funciones de Windows que existan en XP (acá no hace falta ninguna).
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX: `static_cast` en toda conversión que achique (por ejemplo a `std::uint8_t`), nada de comparar con signo contra sin signo.
- Lo más corto posible. El archivo entero no pasa de 120 líneas; sin líneas vacías de más.

## Qué no hacer

- No tocar ningún otro archivo ni agregar funciones a la cabecera. No definir `cubeta_de`, `red_del_nodo` ni `anotar_nodo` (están en `libreta_nodos.cpp`, pedido A2).
- No usar la hora del sistema adentro.
- Devolvé `src/common/protocol/libreta_nodos_fallos.cpp` entero.
