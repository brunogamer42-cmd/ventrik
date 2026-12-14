# Pedido p2p-2-A1: `src/common/protocol/libreta_nodos.h` (archivo nuevo)

Lista de PC a PC, paso 2: la libreta de nodos estilo Kademlia, solo en memoria (sin red, sin hilos, sin archivos, sin reloj). Sirve únicamente para encontrar nodos; la lista de salas no se reparte por partes. El id de un nodo es su huella (32 bytes). Una sola red no la llena y un contacto viejo que sigue contestando no se cambia por uno nuevo.

Archivo nuevo: `src/common/protocol/libreta_nodos.h`. Es exactamente esto (sin comentarios):

```cpp
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "common/cifrado/huella.h"
#include "common/protocol/bytes.h"
#include "common/red/red.h"

namespace ventrik::protocolo {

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

}
```

Lo que usa, tal como está en el proyecto:

- `src/common/cifrado/huella.h:18`: `using Bytes = std::array<std::uint8_t, kBytes>;` dentro de `class Huella` (`kBytes = 32`, línea 17), en `namespace ventrik::cifrado`.
- `src/common/red/red.h:23`: `struct Direccion` y `:31` `using ClaveDeIp = std::array<std::uint8_t, 16>;`, en `namespace ventrik::red`.
- `src/common/protocol/bytes.h:13` `class Lector` y `:39` `class Escritor` (en `namespace ventrik::protocolo`).

Solo las declaraciones: los cuerpos los escriben los pedidos p2p-2-A2 (`libreta_nodos.cpp`) y p2p-2-A3 (`libreta_nodos_bytes.cpp`).

## Reglas del área (docs/invariantes.md)

- **Las pruebas solo contactan 127.x:** en `ventrik_pruebas` la libreta arranca vacía, sin puertas de fábrica.
- **Con el relay en uso el servidor nunca es nodo:** nunca se da a sí mismo al armar una libreta para otro.
- **Lo que entra por libreta, cajón o enlace de entrada tiene que ser público:** nada de 127.x, privada, CGNAT ni enlace local; un nodo de la red local se puede usar, pero nunca se pasa a otros.
- **Una sola red no llena la libreta**, **Un nodo viejo que contesta no se cambia por uno nuevo** y **La libreta guarda solo nodos públicos que contestaron directo** (reglas del paso 2).

## Qué no hacer

- Nada de comentarios, ninguna otra cosa en el archivo, nada de `// namespace` al cerrar.
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX.
- Devolvé `src/common/protocol/libreta_nodos.h` entero.
