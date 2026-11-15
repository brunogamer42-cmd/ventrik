# Pedido 66-24: `src/server/puente_anotar.cpp` (nuevo)

Archivo nuevo `src/server/puente_anotar.cpp`, namespace `ventrik::servidor`. Define tres funciones declaradas en `server/puente_partes.h` (va en el contexto):

```cpp
std::chrono::seconds espera_del_puente(std::uint32_t fallos, std::uint32_t azar);
std::optional<std::uint64_t> probar_tanda(const protocolo::RelayDesafio& desafio,
                                          const cifrado::Huella::Bytes& huella_servidor, std::uint64_t& siguiente,
                                          std::uint32_t intentos);
std::optional<protocolo::RelayAnotar> armar_anotar(const cifrado::IdentidadServidor& identidad,
                                                   const cifrado::Huella::Bytes& huella_relay,
                                                   const protocolo::RelayDesafio& desafio, std::uint64_t prueba);
```

Lo que se usa (ya existe):

- `common/protocol/relay.h` (namespace `ventrik::protocolo`): `struct RelayDesafio { std::array<std::uint8_t, 32> desafio; std::uint8_t dificultad; }`, `struct RelayAnotar { std::array<std::uint8_t, 65> clave; std::vector<std::uint8_t> firma; std::uint64_t prueba_de_trabajo; }`, `constexpr std::uint8_t kDificultadMaxima`, `std::vector<std::uint8_t> lo_que_firma_el_servidor(const cifrado::Huella::Bytes& huella_relay, gsl::span<const std::uint8_t> desafio);`, `bool prueba_de_trabajo_valida(gsl::span<const std::uint8_t> desafio, const cifrado::Huella::Bytes& huella_servidor, std::uint64_t prueba, std::uint8_t dificultad);`
- `common/cifrado/identidad.h`: `identidad.firmante()` devuelve `const cifrado::Clave&`; `Clave::publica()` devuelve `const ClavePublica&` (`std::array<std::uint8_t, 65>`); `Clave::firmar(gsl::span<const std::uint8_t>)` devuelve `std::optional<std::vector<std::uint8_t>>`.

## Comportamiento

1. Includes: `"server/puente_partes.h"`, `<algorithm>`, `<chrono>`, `<cstdint>`, `<optional>`.
2. `espera_del_puente`:
   - `base = std::min<std::int64_t>(kEsperaMinimaDelPuente.count() << std::min<std::uint32_t>(fallos, 8), kEsperaMaximaDelPuente.count())` (en segundos, entero de 64 bits);
   - `resta = base * (azar % 1001) / 4000` (hasta 25 %);
   - devuelve `std::chrono::seconds(base - resta)`.
3. `probar_tanda`:
   - si `desafio.dificultad > protocolo::kDificultadMaxima`, devuelve `std::nullopt` sin tocar `siguiente`;
   - repite `intentos` veces: si `prueba_de_trabajo_valida(desafio.desafio, huella_servidor, siguiente, desafio.dificultad)`, devuelve `siguiente` (sin avanzarlo); si no, `++siguiente`;
   - si se acabaron los intentos, `std::nullopt` (`siguiente` queda en el primero sin probar).
4. `armar_anotar`:
   - `protocolo::RelayAnotar anotar;` `anotar.clave = identidad.firmante().publica();`
   - `auto firma = identidad.firmante().firmar(protocolo::lo_que_firma_el_servidor(huella_relay, desafio.desafio));` si no tiene valor, `std::nullopt`;
   - `anotar.firma = std::move(*firma); anotar.prueba_de_trabajo = prueba;` y devuelve `anotar`.

## Qué no hacer

- Nada de comentarios. Nada de `memcpy`/`new`/`delete`. No registres nada.
- No agregues funciones ni cambies la cabecera.
- Devolvé `src/server/puente_anotar.cpp` entero.
