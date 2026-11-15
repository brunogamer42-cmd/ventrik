# Pedido 66-11: `src/server/voz_numeros.cpp` (archivo nuevo)

Archivo nuevo: `src/server/voz_numeros.cpp`. Implementa cinco funciones de la clase `Voz` que `src/server/voz.h` ya declara. No cambia `voz.h` ni `voz.cpp`.

Encabezado del archivo: `#include "server/voz.h"`, `#include <algorithm>`, `#include <array>`, `#include "common/cifrado/inicio.h"` (da `int cifrado::aleatorio(void* contexto, unsigned char* salida, std::size_t largo);`, 0 = bien), y `namespace ventrik::servidor { ... }`.

## Lo que ya existe y se usa (de voz.h / voz.cpp)

- `std::vector<Persona> personas_;`, `std::map<std::uint64_t, std::size_t> numeros_;` (número → índice en `personas_`), `OpcionesVoz opciones_;`.
- `Persona` tiene `std::uint32_t id`, `std::uint64_t numero = 0`, `std::uint32_t canal`, `Cubeta saludos`, y más campos que no se tocan acá.
- `Persona* buscar(std::uint32_t id);` (en voz.cpp).
- `std::optional<protocolo::ClaveVoz> nueva_clave(Persona& persona, Instante ahora, const Derivar& derivar);` (en voz.cpp; `ClaveVoz` tiene `identidad`, `voz_fija` y `std::uint64_t numero`).
- `Cubeta(double rafaga, double por_segundo, Instante ahora)`.

## Las funciones

```cpp
std::uint64_t Voz::numero_de(std::uint32_t id) const;
```
El `numero` de la persona con ese `id` (buscar con `std::find_if` en `personas_`), o 0 si no está.

```cpp
Voz::Persona* Voz::por_numero(std::uint64_t numero);
```
Busca en `numeros_` (nunca recorre `personas_`). Si no está, o si `numero == 0`, o si el índice guardado no es menor que `personas_.size()`, o si `personas_[indice].numero != numero`: `nullptr`. Si no, `&personas_[indice]`.

```cpp
bool Voz::nuevo_numero(Persona& persona);
```
Hasta 4 intentos. En cada uno: `std::array<unsigned char, 8> azar{}`; si `cifrado::aleatorio(nullptr, azar.data(), azar.size()) != 0`, devolver false. Armar el `std::uint64_t` en little-endian (byte 0 es el más bajo) con un bucle y desplazamientos. Si es distinto de 0 y `numeros_.count(numero) == 0`, ponerlo en `persona.numero` y devolver true. Si los 4 intentos fallan, false.

```cpp
void Voz::reindexar();
```
`numeros_.clear();` y para cada índice `i` de `personas_` con `numero != 0`: `numeros_[personas_[i].numero] = i;`.

```cpp
std::optional<protocolo::ClaveVoz> Voz::alta(std::uint32_t id, std::uint32_t canal, Instante ahora, const Derivar& derivar);
```
1. Si `buscar(id) != nullptr`: `std::nullopt` (no se toca nada).
2. `personas_.emplace_back();` y con una referencia a `personas_.back()`: `id`, `canal`, y `saludos = Cubeta(opciones_.rafaga_saludos_por_ip, opciones_.saludos_por_segundo_por_ip, ahora)`.
3. `std::optional<protocolo::ClaveVoz> clave;` Si `nuevo_numero(persona)`, `clave = nueva_clave(persona, ahora, derivar)`.
4. Si hay `clave`: `clave->numero = persona.numero;`. Si no: `personas_.pop_back();`.
5. Siempre `reindexar();` y devolver `clave`.

## Qué no hacer

- Nada de comentarios. Nada de memcpy ni new/delete.
- Nunca registrar el número (es secreto): nada de printf, registros ni textos.
- No usar `Persona::ip` ni `pendientes_por_ip`.
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX (conversiones con `static_cast`).
- Devolvé `src/server/voz_numeros.cpp` entero.
