# Pedido p2p-3-A1: `src/common/protocol/nodo_mensajes.h` (archivo nuevo)

Lista de PC a PC, paso 3: el servidor como nodo. Los seis mensajes del intercambio entre nodos (126 a 131, dentro de TLS, mismo puerto que la voz). Este archivo solo declara: los cuerpos los escriben los pedidos p2p-3-A2 (`nodo_mensajes.cpp`: 126, 127, 128 y 131) y p2p-3-A2b (`nodo_mensajes_fichas.cpp`: 129 y 130). Los números de mensaje (`TipoMensaje::nodo_hola = 126` a `nodo_listo = 131`) ya están en `mensajes.h`: este archivo no los repite.

Archivo nuevo: `src/common/protocol/nodo_mensajes.h`. Es exactamente esto (sin comentarios):

```cpp
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "common/cifrado/huella.h"
#include "common/protocol/bytes.h"
#include "common/protocol/ficha_firmada.h"

namespace ventrik::protocolo {

constexpr std::size_t kCajonesDeNodo = 64;
constexpr std::size_t kMaximoFichasPorCajon = 128;
constexpr std::size_t kMaximoFichasPorPedido = 8;
constexpr std::size_t kMaximoCuerpoNodo = 40960;
constexpr std::uint16_t kProtocoloDeNodo = 1;

struct NodoHola {
  std::uint16_t protocolo_minimo = kProtocoloDeNodo;
  std::uint16_t protocolo_maximo = kProtocoloDeNodo;
  std::uint64_t ahora = 0;
  std::uint16_t fichas = 0;
  std::array<std::uint64_t, kCajonesDeNodo> resumenes{};
};

struct NodoCajones {
  std::uint16_t protocolo = kProtocoloDeNodo;
  std::uint64_t ahora = 0;
  std::uint16_t fichas = 0;
  std::uint64_t mascara = 0;
};

struct EntradaDeIndiceDeNodo {
  cifrado::Huella::Bytes huella{};
  std::uint64_t fecha = 0;
};

struct NodoIndice {
  std::uint8_t cajon = 0;
  std::vector<EntradaDeIndiceDeNodo> entradas;
};

struct NodoPedirFichas {
  std::vector<cifrado::Huella::Bytes> huellas;
};

struct NodoFichas {
  std::vector<FichaFirmada> fichas;
};

struct NodoListo {};

void escribir(Escritor& escritor, const NodoHola& mensaje);
void leer(Lector& lector, NodoHola& mensaje);
void escribir(Escritor& escritor, const NodoCajones& mensaje);
void leer(Lector& lector, NodoCajones& mensaje);
void escribir(Escritor& escritor, const NodoIndice& mensaje);
void leer(Lector& lector, NodoIndice& mensaje);
void escribir(Escritor& escritor, const NodoPedirFichas& mensaje);
void leer(Lector& lector, NodoPedirFichas& mensaje);
void escribir(Escritor& escritor, const NodoFichas& mensaje);
void leer(Lector& lector, NodoFichas& mensaje);
void escribir(Escritor& escritor, const NodoListo& mensaje);
void leer(Lector& lector, NodoListo& mensaje);

}
```

## Lo que se usa (ya existe; no escribir nada de esto)

- `src/common/cifrado/huella.h:17-18`: dentro de `class Huella` (namespace `ventrik::cifrado`), `static constexpr std::size_t kBytes = 32;` y `using Bytes = std::array<std::uint8_t, kBytes>;`.
- `src/common/protocol/bytes.h:13` `class Lector` y `:39` `class Escritor` (namespace `ventrik::protocolo`).
- `src/common/protocol/ficha_firmada.h:19`: `struct FichaFirmada { cifrado::ClavePublica clave{}; std::uint64_t fecha = 0; FichaPublica publica; std::vector<std::uint8_t> firma; };` (namespace `ventrik::protocolo`).
- Otras cabeceras del protocolo ya declaran `escribir`/`leer` con otros tipos (`mensajes.h`, `lista_del_servidor.h`): son sobrecargas, no chocan.

## Qué es cada mensaje (para entender; los cuerpos van en A2 y A2b)

| Nº | Struct | Bytes en orden (little-endian) | Topes |
|---|---|---|---|
| 126 | `NodoHola` | `u16` protocolo mín., `u16` máx., `u64` ahora (s), `u16` fichas, 64 × `u64` resumen de cajón | 526 B fijos |
| 127 | `NodoCajones` | `u16` protocolo, `u64` ahora, `u16` fichas, `u64` máscara | 20 B fijos |
| 128 | `NodoIndice` | `u8` cajón, `u16` n, n × (32 B huella, `u64` fecha) | cajón < 64, n ≤ 128, huellas en orden creciente sin repetir, cada una de ese cajón (`huella[0] >> 2 == cajon`) |
| 129 | `NodoPedirFichas` | `u8` n, n × 32 B huella | 1 ≤ n ≤ 8 |
| 130 | `NodoFichas` | `u8` n, n × ficha firmada | n ≤ 8, cuerpo ≤ 40.960 B |
| 131 | `NodoListo` | vacío | 0 B |

## Reglas del área (docs/invariantes.md)

- **Con el relay en uso el servidor nunca es nodo:** no atiende el saludo de nodo (126), no guarda ni pasa la lista. Lo decide `puede_ser_nodo`, no este archivo.
- **El intercambio de nodo solo acepta lo pedido y no se queda quieto:** un 130 con una ficha que nadie pidió, un 128 de un cajón fuera de la máscara o repetido, o un 129 de algo que no se mandó cortan el intercambio; los dos lados cortan si el reloj del otro (126 o 127) está a más de 7.200 s. Eso lo hace el intercambio (paso C); acá solo la forma de cada mensaje.
- **La ficha firmada se comprueba sola:** una ficha del 130 se acepta recién cuando `es_ficha_firmada_valida` da verdadero (lo hace la lista, no la lectura).
- **Las fichas sin comprobar no llenan la lista del nodo**, **Las comprobaciones por cajón tienen tope total y por red** y **Una renovación con la misma dirección sigue comprobada:** son de la lista (paso B); los mensajes no guardan estado ni cuentan nada.
- Protocolo: campos de tamaño fijo, little-endian, nunca un struct tal como está en memoria; toda longitud se valida antes de leer o copiar.

## Qué no hacer

- Nada de comentarios, ninguna otra cosa en el archivo, nada de `// namespace` al cerrar.
- No agregar ni sacar campos, valores por defecto, constantes ni funciones.
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX.
- Devolvé `src/common/protocol/nodo_mensajes.h` entero.
