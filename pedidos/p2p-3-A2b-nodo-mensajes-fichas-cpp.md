# Pedido p2p-3-A2b: `src/common/protocol/nodo_mensajes_fichas.cpp` (archivo nuevo)

Lista de PC a PC, paso 3: el servidor como nodo. Escribir y leer dos de los seis mensajes del intercambio entre nodos: 129 (`NodoPedirFichas`, de 1 a 8 huellas) y 130 (`NodoFichas`, hasta 8 fichas firmadas). Los datos vienen de otra PC por la red: toda longitud se valida antes de leer, y un mensaje mal hecho deja el `Lector` con error.

Archivo nuevo: `src/common/protocol/nodo_mensajes_fichas.cpp`, en `namespace ventrik::protocolo`. Define SOLO las cuatro funciones `escribir`/`leer` de `NodoPedirFichas` y `NodoFichas` (con ayudantes `static` o en namespace anónimo). Las de `NodoHola`, `NodoCajones`, `NodoIndice` y `NodoListo` ya están en `nodo_mensajes.cpp` (pedido p2p-3-A2): no escribirlas. Empieza con `#include "common/protocol/nodo_mensajes.h"` y después solo los `#include <...>` de la biblioteca estándar que use (por ejemplo `<algorithm>`). La cabecera (pedido p2p-3-A1) ya existe; lo que toca este archivo es:

```cpp
constexpr std::size_t kMaximoFichasPorPedido = 8;
constexpr std::size_t kMaximoCuerpoNodo = 40960;

struct NodoPedirFichas {
  std::vector<cifrado::Huella::Bytes> huellas;
};

struct NodoFichas {
  std::vector<FichaFirmada> fichas;
};

void escribir(Escritor& escritor, const NodoPedirFichas& mensaje);
void leer(Lector& lector, NodoPedirFichas& mensaje);
void escribir(Escritor& escritor, const NodoFichas& mensaje);
void leer(Lector& lector, NodoFichas& mensaje);
```

## Lo que se usa (ya existe; no escribir nada de esto)

- `src/common/protocol/bytes.h` (namespace `ventrik::protocolo`), todo little-endian:
  - `class Lector`: `std::uint8_t leer_u8();`, `gsl::span<const std::uint8_t> leer_bytes(std::size_t cantidad);` (si no alcanzan los bytes, marca error y devuelve un span vacío: comprobar `size()` antes de copiar), `void marcar_error();`, `bool ok() const;`, `bool terminado() const;` (`ok()` y no queda nada), `std::size_t restante() const;`.
  - `class Escritor`: `void escribir_u8(std::uint8_t);`, `void escribir_bytes(gsl::span<const std::uint8_t> bytes);` (acepta un `std::array` directo), `void marcar_error();`, `bool ok() const;`, `const std::vector<std::uint8_t>& datos() const;`.
- `src/common/cifrado/huella.h:18`: `cifrado::Huella::Bytes` es `std::array<std::uint8_t, 32>`.
- `src/common/protocol/ficha_firmada.h` (namespace `ventrik::protocolo`):
  - `struct FichaFirmada { cifrado::ClavePublica clave{}; std::uint64_t fecha = 0; FichaPublica publica; std::vector<std::uint8_t> firma; };`
  - `void escribir_ficha_firmada(Escritor& escritor, const FichaFirmada& ficha);`
  - `void leer_ficha_firmada(Lector& lector, FichaFirmada& ficha);` (valida sola cada longitud de la ficha; si algo falla, deja el `Lector` con error).

## Qué hace cada función

Regla común de los dos `leer`: empiezan con `mensaje = X{};`; si en cualquier punto algo falla (bytes que no alcanzan, un tope, o sobran bytes al final: `!lector.terminado()`), llaman a `lector.marcar_error()` y dejan `mensaje = X{}`.

**129 `NodoPedirFichas`** (`u8` n, n × 32 bytes de huella).
- `escribir`: si `huellas` está vacío o tiene más de `kMaximoFichasPorPedido`, llama a `escritor.marcar_error()` y no escribe nada. Si no: `u8` cantidad y los 32 bytes de cada huella.
- `leer`: `u8 n`; si `n == 0` o `n > kMaximoFichasPorPedido`, error. Por cada una: `leer_bytes(32)`; si trae menos de 32, error; copiar con `std::copy` a una `cifrado::Huella::Bytes` y agregarla. Al final, si `!lector.terminado()`, error.

**130 `NodoFichas`** (`u8` n, n × ficha firmada; n puede ser 0).
- `escribir`: si `fichas.size() > kMaximoFichasPorPedido`, llama a `escritor.marcar_error()` y no escribe nada. Si no: `u8` cantidad y `escribir_ficha_firmada` de cada una. Si al terminar `escritor.datos().size() > kMaximoCuerpoNodo`, llama a `escritor.marcar_error()`.
- `leer`: si `lector.restante() > kMaximoCuerpoNodo`, error sin leer nada. `u8 n`; si `n > kMaximoFichasPorPedido`, error. Por cada una: `FichaFirmada ficha; leer_ficha_firmada(lector, ficha);`; si `!lector.ok()`, error y se deja de leer; si no, se agrega (con `std::move`). Al final, si `!lector.terminado()`, error.
- Este archivo NO llama a `es_ficha_firmada_valida`: la firma la comprueba la lista al admitir la ficha.

## Reglas del área (docs/invariantes.md)

- **El intercambio de nodo solo acepta lo pedido y no se queda quieto:** un 129 de algo que no se mandó o un 130 con una ficha que nadie pidió cortan el intercambio. Eso lo hace el intercambio (paso C), no este archivo: acá solo la forma de cada mensaje, sin estado ni reloj.
- **La ficha firmada se comprueba sola:** una ficha que no viene de un directorio de confianza se acepta solo si `es_ficha_firmada_valida` da verdadero. Leer el 130 no la acepta: solo la lee; la acepta la lista.
- **Con el relay en uso el servidor nunca es nodo:** lo decide `puede_ser_nodo`; este archivo no toca la red.
- **Las fichas sin comprobar no llenan la lista del nodo**, **Las comprobaciones por cajón tienen tope total y por red** y **Una renovación con la misma dirección sigue comprobada:** son de la lista (paso B); los mensajes no cuentan ni guardan nada.
- Protocolo: todo mensaje de red pasa por el `Lector`, que valida cada longitud antes de copiar; campos de tamaño fijo, little-endian; nunca un struct tal como está en memoria.

## Reglas de código

- Sin comentarios. Nada de `// namespace` al cerrar.
- Prohibido `memcpy`, `strcpy`, `sprintf`, `new` y `delete`, y `reinterpret_cast`: `std::copy`, `std::vector`, `std::array`.
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX: `static_cast` en toda conversión que achique (por ejemplo el tamaño a `std::uint8_t`), nada de comparar con signo contra sin signo.
- Lo más corto posible. El archivo entero no pasa de 80 líneas; sin líneas vacías de más.

## Qué no hacer

- No tocar ningún otro archivo ni agregar funciones a la cabecera.
- No escribir `escribir`/`leer` de `NodoHola`, `NodoCajones`, `NodoIndice` ni `NodoListo` (ya están en `nodo_mensajes.cpp`).
- No usar la hora del sistema adentro.
- Devolvé `src/common/protocol/nodo_mensajes_fichas.cpp` entero.
