# Pedido p2p-1-A2: `src/common/protocol/ficha_firmada.cpp` (archivo nuevo)

Lista de PC a PC, paso 1: la ficha de un servidor que se sostiene sola. El servidor la firma con su clave; cualquiera la comprueba sin ningún directorio. No pasa una ficha cambiada, vencida, de otra clave, ni una por relay que lleve IP.

Archivo nuevo: `src/common/protocol/ficha_firmada.cpp`, en `namespace ventrik::protocolo`. Empieza con `#include "common/protocol/ficha_firmada.h"` y después solo los `#include <...>` de la biblioteca estándar que use (por ejemplo `<algorithm>`, `<string_view>`, `<utility>`). La cabecera (pedido p2p-1-A1) ya existe y es esta:

```cpp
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
```

## Lo que se usa (ya existe; no escribir nada de esto)

- `src/common/cifrado/clave.h` (namespace `ventrik::cifrado`):
  - línea 18: `constexpr std::size_t kBytesClavePublica = 65;`
  - línea 19: `constexpr std::size_t kMaximoFirma = 72;`
  - línea 33: `const Huella& huella() const;` (método de `Clave`)
  - línea 34: `const ClavePublica& publica() const;`
  - línea 35: `std::optional<std::vector<std::uint8_t>> firmar(gsl::span<const std::uint8_t> datos) const;`
  - línea 48: `std::optional<Huella> huella_de_publica(const ClavePublica& publica);`
  - línea 50: `bool verificar_firma(const ClavePublica& publica, gsl::span<const std::uint8_t> datos, gsl::span<const std::uint8_t> firma);`
- `src/common/cifrado/huella.h`: `class Huella` con `using Bytes = std::array<std::uint8_t, 32>;`, `explicit Huella(const Bytes& bytes)`, `const Bytes& bytes() const`, y en la línea 31 `bool operator==(const Huella& a, const Huella& b);` (compara en tiempo constante: usar este para comparar huellas).
- `src/common/protocol/directorio_fichas.h`:
  - línea 26: `struct FichaPublica { cifrado::Huella::Bytes huella{}; std::uint16_t version_de_protocolo = 0; Ficha ficha; std::optional<red::Direccion> directo; std::optional<RelayDeFicha> relay; std::uint16_t ms_al_relay = kSinMedir; };`
  - línea 36: `bool es_ficha_publica_aceptable(const FichaPublica& ficha, const ReglasDeEnlace& reglas);`
  - línea 39: `void escribir_ficha_publica(Escritor& escritor, const FichaPublica& ficha);` (marca error en el escritor si la ficha tiene directo y relay juntos, o ninguno)
  - línea 40: `void leer_ficha_publica(Lector& lector, FichaPublica& ficha);`
- `src/common/protocol/caminos.h:87`: `struct ReglasDeEnlace { std::vector<red::Subred> redes; bool permitir_esta_pc = false; };`
- `src/common/protocol/bytes.h`:
  - `Lector`: `explicit Lector(gsl::span<const std::uint8_t> datos)`, `std::uint8_t leer_u8()`, `std::uint64_t leer_u64()`, `gsl::span<const std::uint8_t> leer_bytes(std::size_t cantidad)`, `void marcar_error()`, `bool ok() const`.
  - `Escritor`: `Escritor() = default`, `void escribir_u8(std::uint8_t)`, `void escribir_u64(std::uint64_t)`, `void escribir_bytes(gsl::span<const std::uint8_t>)`, `void marcar_error()`, `bool ok() const`, `const std::vector<std::uint8_t>& datos() const`, `std::vector<std::uint8_t> soltar() &&`.

## Qué hace cada función

**`lo_que_firma_la_ficha(ficha)`**: devuelve, en este orden, los 16 bytes del texto `kEtiquetaFichaFirmada` (sin el cero del final), los 65 bytes de `ficha.clave`, `ficha.fecha` como u64 little-endian (`escribir_u64` de un `Escritor`) y los bytes de `escribir_ficha_publica(escritor, ficha.publica)`. Si el escritor quedó con error (`!ok()`), devuelve un vector vacío. La firma no entra.

**`firmar_ficha(publica, clave, fecha)`**: arma una `FichaFirmada` con `clave = clave.publica()`, `fecha = fecha`, `publica = publica` pero con `publica.huella = clave.huella().bytes()`. Si `lo_que_firma_la_ficha` da vacío, `std::nullopt`. Si `clave.firmar(...)` da `std::nullopt`, `std::nullopt`. Si no, guarda la firma y devuelve la ficha.

**`es_ficha_firmada_valida(ficha, ahora)`** (`fecha` y `ahora` son segundos): devuelve `false` si pasa cualquiera de estas, y `true` si ninguna:
1. `huella_de_publica(ficha.clave)` da `std::nullopt`, o la huella que da no es igual (con el `operator==` de `Huella`) a `cifrado::Huella(ficha.publica.huella)`.
2. Viene del futuro de más: `ficha.fecha > ahora && ficha.fecha - ahora > kMargenDeRelojDeFicha`.
3. Vencida: `ahora > ficha.fecha && ahora - ficha.fecha > kSegundosDeVidaDeFicha + kMargenDeRelojDeFicha`.
4. `!es_ficha_publica_aceptable(ficha.publica, ReglasDeEnlace{})`.
5. `ficha.firma.size() < kMinimoFirmaDeFicha || ficha.firma.size() > cifrado::kMaximoFirma`.
6. `lo_que_firma_la_ficha(ficha)` da vacío.
7. `!cifrado::verificar_firma(ficha.clave, datos, ficha.firma)`.
Nunca sumar a `ahora` ni a `fecha` (se desbordan con valores grandes): solo restar después de comparar, como arriba.

**`escribir_ficha_firmada(escritor, ficha)`**: si `ficha.clave[0] != 0x04`, o el largo de `ficha.firma` está fuera de `kMinimoFirmaDeFicha..cifrado::kMaximoFirma`, llama `escritor.marcar_error()` y no escribe nada. Si no, escribe en orden: los 65 bytes de la clave, `escribir_u64(fecha)`, `escribir_u8(largo de la firma)`, los bytes de la firma y `escribir_ficha_publica(escritor, ficha.publica)`.

**`leer_ficha_firmada(lector, ficha)`**: empieza con `ficha = FichaFirmada{};`. Lee 65 bytes con `leer_bytes`; si vinieron menos o el primero no es `0x04`, `lector.marcar_error()` y vuelve. Copia esos bytes a `ficha.clave` con `std::copy`. Lee `fecha` con `leer_u64`. Lee el largo con `leer_u8`; si está fuera de `kMinimoFirmaDeFicha..cifrado::kMaximoFirma`, `marcar_error()` y vuelve. Lee ese largo con `leer_bytes`; si vinieron menos, `marcar_error()` y vuelve; si no, `ficha.firma.assign(...)`. Al final `leer_ficha_publica(lector, ficha.publica)`. Si al terminar `!lector.ok()`, deja `ficha = FichaFirmada{};`.

## Reglas del área (docs/invariantes.md)

- **Una ficha nunca apunta a una dirección que no es pública:** el programa no acepta una ficha que apunte a 127.x, privada, CGNAT (100.64/10) o de enlace local, ni un relay con un camino así (`es_ficha_publica_aceptable` con `ReglasDeEnlace{}`, nunca con `permitir_esta_pc`). Ningún camino de una ficha lleva un puerto menor a 1024.
- **Una ficha por relay nunca lleva IP:** la ficha publicada por relay no lleva `Direccion`; la lectura rechaza las dos cosas juntas.

## Reglas de código

- Sin comentarios. Nada de `// namespace` al cerrar.
- Prohibido `memcpy`, `strcpy`, `sprintf`, `new` y `delete`: `std::vector`, `std::copy`, `gsl::span`.
- Todo dato de afuera se lee con `Lector`, que valida cada largo; little-endian; nunca copiar structs tal como están en memoria.
- Cifrado solo con las funciones de `cifrado::` de arriba (Mbed TLS por dentro); nada propio.
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX: sin conversiones que pierdan datos sin `static_cast` (por ejemplo el largo de la firma a `std::uint8_t`).
- Lo más corto posible: no repetir lo que ya hacen `escribir_ficha_publica`, `leer_ficha_publica` ni `es_ficha_publica_aceptable`.

## Qué no hacer

- No tocar ningún otro archivo ni agregar funciones a la cabecera.
- No usar la hora del sistema adentro: `ahora` y `fecha` llegan como argumento.
- Devolvé `src/common/protocol/ficha_firmada.cpp` entero.
