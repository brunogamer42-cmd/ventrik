# Pedido 66-28: `src/server/puente_datos.cpp` (nuevo): DatosDelRelay

Archivo nuevo `src/server/puente_datos.cpp`, namespace `ventrik::servidor`. Define todo lo de `DatosDelRelay` declarado en `server/puente_consulta.h` (va en el contexto: `struct Abriendo { red::Socket socket; red::Direccion ip; protocolo::Pase32 pase{}; Instante limite{}; }`, `abriendo_`, `listas_`, `fallidas_`). `ConsultaAlRelay` NO va acá.

Lo que se usa (ya existe):

- `red::Socket red::empezar_a_conectar(const red::Direccion&)`; `red::Conectando red::revisar_conexion(const red::Socket&)` con `enum class Conectando { esperar, listo, fallo }`; `Socket::valido()`, `Socket::get()` (devuelve `std::uintptr_t`).
- `std::array<std::uint8_t, protocolo::kBytesSaludoBinario> protocolo::armar_saludo(const protocolo::SaludoBinario&)` con `SaludoBinario { ClaseDeSaludo clase; std::array<std::uint8_t, 32> valor; }` y `ClaseDeSaludo::datos` (common/protocol/relay.h).
- `cifrado::borrar(gsl::span<std::uint8_t>)` (common/cifrado/secreto.h).
- `NuevaPorRelay { red::Socket socket; red::Direccion ip; protocolo::Pase32 pase; }`, `kPuentesAMedioAbrir` (4), `kPersonasEnEspera` (64), `kPlazoDelPuente` (10 s), de puente_partes.h.
- Para mandar por TCP se usa `send` de Winsock directo, como ya hace `src/server/prueba_de_puerto.cpp`: `send(static_cast<SOCKET>(socket.get()), reinterpret_cast<const char*>(datos.data()), static_cast<int>(datos.size()), 0)`.

## Comportamiento

1. Includes: `"server/puente_consulta.h"`, `<winsock2.h>`, `<utility>`, `"common/cifrado/secreto.h"`.
2. `abrir(relay, pase, ip, ahora)`: devuelve `false` sin hacer nada si `relay.empty()`, si `abriendo_.size() >= kPuentesAMedioAbrir` o si `listas_.size() >= kPersonasEnEspera`. Si no: `auto socket = red::empezar_a_conectar(relay.front());` si no es válido, `false`. Si es válido, `abriendo_.push_back(Abriendo{std::move(socket), ip, pase, ahora + kPlazoDelPuente});` y `true`.
3. `atender(ahora)`: recorre `abriendo_` (borrando con índice o iterador, sin saltear ninguno). Para cada una:
   - si `ahora >= limite`, se descarta;
   - si no, `switch (red::revisar_conexion(socket))`: `esperar` → queda; `fallo` → se descarta; `listo` → `const auto saludo = protocolo::armar_saludo({protocolo::ClaseDeSaludo::datos, pase});` se manda con un solo `send`; si mandó los 34 bytes enteros, `listas_.push_back(NuevaPorRelay{std::move(socket), ip, pase});` y en cualquier caso sale de `abriendo_`.
   - El pase de cada una que se descarta (por plazo, por `fallo` o porque el `send` no mandó los 34 bytes) se agrega a `fallidas_`.
   - Toda `Abriendo` que sale de la lista (descartada o lista) pasa antes por `cifrado::borrar(abriendo.pase)`. El socket de la descartada se cierra solo al destruirse.
4. `sockets()`: un puntero al `socket` de cada `Abriendo`.
5. `tomar()`: `return std::exchange(listas_, {});` y `tomar_fallidas()`: `return std::exchange(fallidas_, {});`
6. `cerrar()`: borra con `cifrado::borrar` el pase de cada `Abriendo`, de cada `NuevaPorRelay` de `listas_` y de cada uno de `fallidas_`, y vacía las tres listas.

## Qué no hacer

- Nada de comentarios. Nada de `memcpy`/`new`/`delete`. Nunca registres pases ni direcciones.
- No escribas `ConsultaAlRelay` acá. No cambies la cabecera.
- Devolvé `src/server/puente_datos.cpp` entero.
