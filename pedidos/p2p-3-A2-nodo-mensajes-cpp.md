# Pedido p2p-3-A2: `src/common/protocol/nodo_mensajes.cpp` (archivo nuevo)

Lista de PC a PC, paso 3: el servidor como nodo. Escribir y leer cuatro de los seis mensajes del intercambio entre nodos: 126 (`NodoHola`), 127 (`NodoCajones`), 128 (`NodoIndice`) y 131 (`NodoListo`). Los datos vienen de otra PC por la red: toda longitud se valida antes de leer, y un mensaje mal hecho deja el `Lector` con error.

Archivo nuevo: `src/common/protocol/nodo_mensajes.cpp`, en `namespace ventrik::protocolo`. Define SOLO las ocho funciones `escribir`/`leer` de `NodoHola`, `NodoCajones`, `NodoIndice` y `NodoListo` (con ayudantes `static` o en namespace anónimo). Las de `NodoPedirFichas` y `NodoFichas` van en otro archivo (pedido p2p-3-A2b): no escribirlas. Empieza con `#include "common/protocol/nodo_mensajes.h"` y después solo los `#include <...>` de la biblioteca estándar que use (por ejemplo `<algorithm>`). La cabecera (pedido p2p-3-A1) ya existe y es esta:

```cpp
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
```

## Lo que se usa (ya existe; no escribir nada de esto)

- `src/common/protocol/bytes.h` (namespace `ventrik::protocolo`), todo little-endian:
  - `class Lector`: `std::uint8_t leer_u8();`, `std::uint16_t leer_u16();`, `std::uint64_t leer_u64();`, `gsl::span<const std::uint8_t> leer_bytes(std::size_t cantidad);` (si no alcanzan los bytes, marca error y devuelve un span más corto o vacío: comprobar `size()` antes de copiar), `void marcar_error();`, `bool ok() const;`, `bool terminado() const;` (`ok()` y no queda nada), `std::size_t restante() const;`. Una vez con error, las lecturas siguientes devuelven 0 y siguen con error.
  - `class Escritor`: `void escribir_u8(std::uint8_t);`, `void escribir_u16(std::uint16_t);`, `void escribir_u64(std::uint64_t);`, `void escribir_bytes(gsl::span<const std::uint8_t> bytes);` (acepta un `std::array` directo), `void marcar_error();`, `bool ok() const;`.
- `src/common/cifrado/huella.h:18`: `cifrado::Huella::Bytes` es `std::array<std::uint8_t, 32>` (se compara con `<` y `==`).

## Qué hace cada función

Regla común de los cuatro `leer`: empiezan con `mensaje = X{};`; si en cualquier punto algo falla (bytes que no alcanzan, un tope, o sobran bytes al final: `!lector.terminado()`), llaman a `lector.marcar_error()` y dejan `mensaje = X{}`. Un ayudante chico (por ejemplo `template <typename T> void cerrar(Lector&, T&)`: si `!lector.terminado()`, marca error y pone `T{}`) evita repetirlo.

**126 `NodoHola`** (526 bytes fijos). `escribir`: `u16 protocolo_minimo`, `u16 protocolo_maximo`, `u64 ahora`, `u16 fichas`, y los 64 `resumenes` como `u64` en orden. `leer`: lo mismo en el mismo orden, y cerrar.

**127 `NodoCajones`** (20 bytes fijos). `escribir`: `u16 protocolo`, `u64 ahora`, `u16 fichas`, `u64 mascara`. `leer`: lo mismo, y cerrar.

**128 `NodoIndice`**. Una entrada es válida en el índice si `entrada.huella[0] >> 2 == cajon`, y la lista es válida si las huellas van en orden estrictamente creciente (`anterior.huella < siguiente.huella`: sin repetir).
- `escribir`: si `cajon >= kCajonesDeNodo`, o `entradas.size() > kMaximoFichasPorCajon`, o alguna entrada es de otro cajón, o no van en orden estrictamente creciente, llama a `escritor.marcar_error()` y no escribe nada. Si no: `u8 cajon`, `u16` cantidad de entradas, y por cada una los 32 bytes de `huella` y `u64 fecha`.
- `leer`: `u8 cajon`; si `cajon >= kCajonesDeNodo`, error. `u16 n`; si `n > kMaximoFichasPorCajon`, error (antes de reservar ni leer las entradas). Por cada una: `leer_bytes(32)`; si el span trae menos de 32, error; copiar con `std::copy` a `huella`; `leer_u64` a `fecha`. Si la entrada es de otro cajón, o su huella no es mayor que la anterior, error. Al final, cerrar.

**131 `NodoListo`** (vacío). `escribir`: no escribe nada (el parámetro sin nombre o con `static_cast<void>` para /W4). `leer`: solo cerrar (un byte de más es error).

## Reglas del área (docs/invariantes.md)

- **El intercambio de nodo solo acepta lo pedido y no se queda quieto:** un 128 de un cajón fuera de la máscara o repetido, un 129 de algo que no se mandó o un 130 con una ficha que nadie pidió cortan el intercambio, y los dos lados cortan si el reloj del otro (126 o 127) está a más de 7.200 s. Eso lo hace el intercambio (paso C), no este archivo: acá solo la forma de cada mensaje, sin estado ni reloj.
- **Con el relay en uso el servidor nunca es nodo:** lo decide `puede_ser_nodo`; este archivo no toca la red.
- **Las fichas sin comprobar no llenan la lista del nodo**, **Las comprobaciones por cajón tienen tope total y por red** y **Una renovación con la misma dirección sigue comprobada:** son de la lista (paso B); los mensajes no cuentan ni guardan nada.
- Protocolo: todo mensaje de red pasa por el `Lector`, que valida cada longitud antes de copiar; campos de tamaño fijo, little-endian; nunca un struct tal como está en memoria.

## Reglas de código

- Sin comentarios. Nada de `// namespace` al cerrar.
- Prohibido `memcpy`, `strcpy`, `sprintf`, `new` y `delete`, y `reinterpret_cast`: `std::copy`, `std::vector`, `std::array`.
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX: `static_cast` en toda conversión que achique (por ejemplo el tamaño a `std::uint16_t`), nada de comparar con signo contra sin signo.
- Lo más corto posible. El archivo entero no pasa de 110 líneas; sin líneas vacías de más.

## Qué no hacer

- No tocar ningún otro archivo ni agregar funciones a la cabecera.
- No escribir `escribir`/`leer` de `NodoPedirFichas` ni de `NodoFichas` (son del pedido p2p-3-A2b).
- No usar la hora del sistema adentro.
- Devolvé `src/common/protocol/nodo_mensajes.cpp` entero.
