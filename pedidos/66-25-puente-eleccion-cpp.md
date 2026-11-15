# Pedido 66-25: `src/server/puente_eleccion.cpp` (nuevo)

Archivo nuevo `src/server/puente_eleccion.cpp`, namespace `ventrik::servidor`. Define la clase `EleccionDeRelay` de `server/puente_partes.h` (va en el contexto; ahí están los miembros `relays_`, `actual_`, `fallos_`, `cuando_`, `resolucion_` y la declaración `struct Resolucion;`).

Lo que se usa (ya existe):

- `std::vector<red::Direccion> red::resolver(std::string_view nombre, std::uint16_t puerto);` (common/red/red.h; bloquea, por eso va en un hilo).
- `protocolo::RelayConocido { std::string nombre; Camino camino; cifrado::Huella::Bytes huella; }` y `Camino { TipoDeCamino tipo; red::Direccion direccion; std::string nombre; }`, con `TipoDeCamino::nombre` cuando es por nombre (el puerto está en `camino.direccion.puerto`). `protocolo::kMaximoRelays` (8).
- `std::chrono::seconds espera_del_puente(std::uint32_t fallos, std::uint32_t azar);` (puente_partes.h).
- `int cifrado::aleatorio(void* contexto, unsigned char* salida, std::size_t largo);` de `"common/cifrado/inicio.h"`, llamada con `nullptr` de contexto.

## Comportamiento

1. Includes: `"server/puente_partes.h"`, `"common/cifrado/inicio.h"`, `<mutex>`, `<string>`, `<thread>`, `<utility>`.
2. `struct EleccionDeRelay::Resolucion { std::mutex candado; std::vector<red::Direccion> direcciones; bool listo = false; };`
3. `~EleccionDeRelay()` llama a `cerrar()`.
4. `empezar(relays, ahora)`: `resolucion_.reset()`; si `relays.size() > protocolo::kMaximoRelays`, los recorta a ese tope; `relays_ = std::move(relays)`; `actual_ = 0; fallos_ = 0; cuando_ = ahora;`
5. `siguiente(ahora)`:
   - si `relays_.empty()` o `ahora < cuando_`, `std::nullopt`;
   - `const auto& relay = relays_[actual_];`
   - si `relay.camino.tipo != protocolo::TipoDeCamino::nombre`, devuelve `std::make_pair(std::vector<red::Direccion>{relay.camino.direccion}, relay)`;
   - si no hay `resolucion_`: la crea con `std::make_shared<Resolucion>()`, copia a variables locales `nombre` y `puerto`, y arranca `std::thread([resolucion = resolucion_, nombre, puerto] { auto direcciones = red::resolver(nombre, puerto); std::lock_guard<std::mutex> candado(resolucion->candado); resolucion->direcciones = std::move(direcciones); resolucion->listo = true; }).detach();` y devuelve `std::nullopt`. Si crear el hilo tira `std::system_error`, lo atrapa, hace `fallo(ahora)` y devuelve `std::nullopt`;
   - si hay `resolucion_`: con su candado, si `!listo` devuelve `std::nullopt`; si no, saca `direcciones` (move) y suelta el candado; `resolucion_.reset()`; si `direcciones.size() > 16`, recorta a 16; si quedó vacía, `fallo(ahora)` y `std::nullopt`; si no, `std::make_pair(std::move(direcciones), relay)`.
6. `fallo(ahora)`: `resolucion_.reset()`; si `relays_.empty()` vuelve; `actual_ = (actual_ + 1) % relays_.size();` si `actual_ != 0`, `cuando_ = ahora;` si `actual_ == 0` (dio toda la vuelta): `std::uint32_t azar = 0;` lo llena con `cifrado::aleatorio(nullptr, reinterpret_cast<unsigned char*>(&azar), sizeof azar)`, `++fallos_` (sin pasar de 1000) y `cuando_ = ahora + espera_del_puente(fallos_, azar);`
7. `anda()`: `fallos_ = 0;`
8. `cerrar()`: `resolucion_.reset(); relays_.clear(); actual_ = 0;`

El hilo suelto solo toca su `Resolucion` (la sostiene su propio shared_ptr): nunca `this`.

## Qué no hacer

- Nada de comentarios. Nada de `new`/`delete`. No registres nada.
- No esperes ni hagas `join` del hilo: nunca bloquear.
- Devolvé `src/server/puente_eleccion.cpp` entero.
