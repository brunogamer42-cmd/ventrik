# Pedido p2p-2-A2: `src/common/protocol/libreta_nodos.cpp` (archivo nuevo)

Lista de PC a PC, paso 2: la libreta de nodos estilo Kademlia, en memoria. Cubetas por distancia XOR entre huellas, 8 nodos por cubeta, topes por red (/24 en IPv4, /48 en IPv6) para que una sola red no la llene, y la regla de Kademlia: un nodo viejo que sigue contestando no se cambia por uno nuevo (el nuevo espera hasta que el viejo falle 3 veces). Sin red, sin hilos, sin archivos, sin reloj: `ahora` llega como argumento.

Archivo nuevo: `src/common/protocol/libreta_nodos.cpp`, en `namespace ventrik::protocolo`. Define SOLO `cubeta_de`, `red_del_nodo` y `anotar_nodo` (con sus ayudantes `static` o en namespace anónimo). `anotar_fallo` y `nodos_mas_cercanos` van en otro archivo (pedido p2p-2-A2b): no escribirlas. Empieza con `#include "common/protocol/libreta_nodos.h"`, después `#include "common/protocol/caminos.h"`, y solo los `#include <...>` de la biblioteca estándar que use (por ejemplo `<algorithm>`). Este archivo NO tiene `escribir_libreta` ni `leer_libreta` (pedido p2p-2-A3), ni `anotar_fallo` ni `nodos_mas_cercanos` (pedido p2p-2-A2b). La cabecera (pedido p2p-2-A1) ya existe y es esta:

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

## Lo que se usa (ya existe; no escribir nada de esto)

- `src/common/cifrado/huella.h:18`: `using Bytes = std::array<std::uint8_t, 32>;` (es un `std::array`: se compara con `==`).
- `src/common/red/red.h` (namespace `ventrik::red`):
  - línea 23: `struct Direccion { std::uint32_t ipv4 = 0; std::uint16_t puerto = kPuertoPredeterminado; Familia familia = Familia::ipv4; std::array<std::uint8_t, 16> ipv6{}; std::uint32_t zona = 0; };`
  - línea 21: `enum class Familia : std::uint8_t { ipv4 = 4, ipv6 = 6 };`
  - línea 31: `using ClaveDeIp = std::array<std::uint8_t, 16>;`
  - línea 53: `bool operator==(const Direccion& a, const Direccion& b);`
  - línea 56: `ClaveDeIp clave_de_ip(const Direccion& direccion);` (IPv4 queda como `::ffff:a.b.c.d`: bytes 10 y 11 en `0xFF`, bytes 12 a 15 la IP; IPv6 queda tal cual).
  - línea 57: `Direccion normalizada(const Direccion& direccion);` (pasa `::ffff:a.b.c.d` a IPv4).
- `src/common/protocol/caminos.h` (namespace `ventrik::protocolo`):
  - línea 87: `struct ReglasDeEnlace { std::vector<red::Subred> redes; bool permitir_esta_pc = false; };`
  - línea 105: `bool es_direccion_aceptable(const red::Direccion& direccion, const ReglasDeEnlace& reglas);` (con `ReglasDeEnlace{}` rechaza puerto < 1024, 0.x, 127.x, privadas, CGNAT 100.64/10, enlace local, multicast y lo mismo en IPv6).

## Qué hace cada función

**`cubeta_de(propia, id)`**: recorre los 32 bytes; en el primero donde `propia[i] ^ id[i]` no es cero, devuelve `i * 8` más la cantidad de ceros a la izquierda de ese byte (de 0 a 7). Si son iguales en todo, devuelve `kCubetaPropia`. Ejemplos con `propia` en ceros: primer byte `0x80` da 0, `0x40` da 1, `0x01` da 7; segundo byte `0x80` (primero en cero) da 8.

**`red_del_nodo(direccion)`**: `clave = red::clave_de_ip(red::normalizada(direccion))`. Si `normalizada(direccion).familia == red::Familia::ipv4`, pone en cero el byte 15 (queda la /24); si no, pone en cero los bytes 6 a 15 (queda la /48). Devuelve `clave`. El puerto no cuenta.

**`anotar_nodo(libreta, id, direccion, ahora)`**: se llama solo cuando ese nodo contestó directo. Pasos:
1. `dir = red::normalizada(direccion)`. Si `id == libreta.propia`, o `dir.zona != 0`, o `!es_direccion_aceptable(dir, ReglasDeEnlace{})`, devuelve `Anotado::rechazado` sin tocar nada.
2. Si `id` está en `activos`: si su `direccion == dir`, le pone `visto = ahora` y `fallos = 0`, lo mueve al final de `activos` (el resto conserva su orden; por ejemplo con `std::rotate`) y devuelve `Anotado::actualizado`. Si su dirección es otra, lo borra de `activos` y sigue. Si `id` está en `espera`, lo borra de `espera` y sigue.
3. Con `c = cubeta_de(libreta.propia, id)` y `r = red_del_nodo(dir)`, cuenta entre `activos` y `espera` juntos: los de la misma red (`red_del_nodo(n.direccion) == r`) y, de esos, los de la misma cubeta (`cubeta_de(libreta.propia, n.id) == c`). Si los de la misma red en la cubeta son `>= kNodosDeUnaRedPorCubeta`, o los de la misma red en total son `>= kNodosDeUnaRedEnLibreta`, devuelve `Anotado::rechazado`.
4. `Nodo nuevo{id, dir, ahora, 0}`. Si los `activos` de la cubeta `c` son menos de `kNodosPorCubeta` y `activos.size() < kMaximoNodosEnLibreta`, lo agrega al final de `activos` y devuelve `Anotado::agregado`.
5. Si no, va a `espera`: si los de `espera` de la cubeta `c` ya son `>= kEsperaPorCubeta`, borra el primero (el más viejo) de esa cubeta en `espera`; si no, y `espera.size() >= kMaximoNodosEnEspera`, borra `espera.front()`. Lo agrega al final de `espera` y devuelve `Anotado::en_espera`. Nunca saca a un activo para hacerle lugar.

## Reglas del área (docs/invariantes.md)

- **UPnP con el relay activado:** con el relay activado no se abre UPnP. La libreta no toca la red: no abre UPnP ni nada.
- **Las pruebas solo contactan 127.x:** en `ventrik_pruebas` la libreta arranca vacía, sin puertas de fábrica.
- **Con el relay en uso el servidor nunca es nodo:** nunca se da a sí mismo al armar una libreta para otro (acá: `anotar_nodo` rechaza la propia huella).
- **Lo que entra por libreta, cajón o enlace de entrada tiene que ser público:** con `ReglasDeEnlace{}`, nunca `permitir_esta_pc`; un nodo de la red local se puede usar, pero no entra a la libreta ni se pasa.
- **Un servidor es nodo solo con alcance sostenido** y **Una sola puerta es una sola fuente:** las deciden los pasos 3 y 5; la libreta no las debilita.
- **Una sola red no llena la libreta:** como mucho `kNodosDeUnaRedPorCubeta` por cubeta y `kNodosDeUnaRedEnLibreta` en total por /24 o /48, contando activos y espera juntos.
- **Un nodo viejo que contesta no se cambia por uno nuevo:** el nuevo espera y nunca saca a un activo (la salida por fallos la hace `anotar_fallo`, en el pedido A2b).
- **La libreta guarda solo nodos públicos que contestaron directo:** nunca la propia huella, nunca 127.x (tampoco en pruebas), privada, CGNAT, enlace local, zona IPv6 ni puerto < 1024.

## Reglas de código

- Sin comentarios. Nada de `// namespace` al cerrar.
- Prohibido `memcpy`, `strcpy`, `sprintf`, `new` y `delete`: `std::vector`, `std::array`, algoritmos de `<algorithm>`.
- Solo funciones de Windows que existan en XP (acá no hace falta ninguna).
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX: `static_cast` en toda conversión que achique (por ejemplo a `std::uint8_t`), nada de comparar con signo contra sin signo.
- Lo más corto posible: reusar `red::clave_de_ip`, `red::normalizada` y `es_direccion_aceptable`; una función `static` chica para buscar por id si se repite. El archivo entero no pasa de 120 líneas; sin líneas vacías de más.

## Qué no hacer

- No tocar ningún otro archivo ni agregar funciones a la cabecera.
- No usar la hora del sistema adentro.
- Devolvé `src/common/protocol/libreta_nodos.cpp` entero.
