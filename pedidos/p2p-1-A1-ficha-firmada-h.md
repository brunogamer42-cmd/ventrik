# Pedido p2p-1-A1: `src/common/protocol/ficha_firmada.h` (archivo nuevo)

Lista de PC a PC, paso 1: la ficha de un servidor que se sostiene sola. La firma el servidor con su clave y cualquiera la comprueba sin preguntarle a ningún directorio.

Archivo nuevo: `src/common/protocol/ficha_firmada.h`. Es exactamente esto (sin comentarios):

```cpp
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "common/cifrado/clave.h"
#include "common/protocol/bytes.h"
#include "common/protocol/directorio_fichas.h"

namespace ventrik::protocolo {

constexpr char kEtiquetaFichaFirmada[] = "ventrik ficha v1";
constexpr std::uint64_t kSegundosDeVidaDeFicha = 1800;
constexpr std::uint64_t kMargenDeRelojDeFicha = 7200;
constexpr std::size_t kMinimoFirmaDeFicha = 8;

struct FichaFirmada {
  cifrado::ClavePublica clave{};
  std::uint64_t fecha = 0;
  FichaPublica publica;
  std::vector<std::uint8_t> firma;
};

std::vector<std::uint8_t> lo_que_firma_la_ficha(const FichaFirmada& ficha);
std::optional<FichaFirmada> firmar_ficha(const FichaPublica& publica, const cifrado::Clave& clave, std::uint64_t fecha);
bool es_ficha_firmada_valida(const FichaFirmada& ficha, std::uint64_t ahora);
void escribir_ficha_firmada(Escritor& escritor, const FichaFirmada& ficha);
void leer_ficha_firmada(Lector& lector, FichaFirmada& ficha);

}
```

Lo que usa, tal como está en el proyecto:

- `src/common/cifrado/clave.h:20`: `using ClavePublica = std::array<std::uint8_t, kBytesClavePublica>;` (65 bytes, línea 18), en `namespace ventrik::cifrado`; `class Clave` en la línea 23.
- `src/common/protocol/directorio_fichas.h:26`: `struct FichaPublica` (en `namespace ventrik::protocolo`).
- `src/common/protocol/bytes.h:13` `class Lector` y `:39` `class Escritor`.

Solo las declaraciones: los cuerpos los escribe el pedido p2p-1-A2 en `ficha_firmada.cpp`.

## Reglas del área (docs/invariantes.md)

- **Una ficha nunca apunta a una dirección que no es pública:** el programa no acepta una ficha que apunte a 127.x, privada, CGNAT o de enlace local (`es_ficha_publica_aceptable` con `ReglasDeEnlace{}`), ni con un puerto menor a 1024.
- **Una ficha por relay nunca lleva IP:** la ficha publicada por relay no lleva `Direccion`; la lectura rechaza las dos cosas juntas.

## Qué no hacer

- Nada de comentarios, ninguna otra cosa en el archivo, nada de `// namespace` al cerrar.
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX.
- Devolvé `src/common/protocol/ficha_firmada.h` entero.
