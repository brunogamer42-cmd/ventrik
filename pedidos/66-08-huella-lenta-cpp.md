# Pedido 66-08: `src/common/protocol/huella_lenta.cpp` (archivo nuevo)

Archivo nuevo: `src/common/protocol/huella_lenta.cpp`. Implementa lo que declara `huella_lenta.h`:

```cpp
constexpr cifrado::Argon2 kArgon2HuellaLenta{16 * 1024, 2};
std::optional<std::array<std::uint8_t, kBytesHuellaLenta>> huella_lenta(const CodigoCorto& codigo,
                                                                       const cifrado::Huella::Bytes& huella_relay);
```

## Comportamiento

1. `std::string texto = codigo_a_texto(codigo);` (de `common/protocol/caminos.h`: da las 8 letras ya normalizadas, con su forma de siempre, `XXXX-XXXX`). Si el código tiene una letra fuera del alfabeto, `codigo_a_texto` da texto vacío: en ese caso devolver `std::nullopt` sin llamar a Argon2.
2. `std::array<std::uint8_t, kBytesHuellaLenta> salida{};`
3. `const bool ok = cifrado::derivar_argon2(texto, huella_relay, kArgon2HuellaLenta, salida);` (de `common/cifrado/sobre.h`: `bool derivar_argon2(std::string_view contrasena, gsl::span<const std::uint8_t> sal, const Argon2& valores, gsl::span<std::uint8_t> salida)`). La sal son los 32 B de la huella del relay, tal cual.
4. Borrar el texto antes de salir, en los dos caminos: `mbedtls_platform_zeroize(texto.data(), texto.size());` (include `<mbedtls/platform_util.h>`). Si `!ok`, borrar también `salida` igual y devolver `std::nullopt`.
5. Si `ok`, devolver `salida`.

Archivo: primero `#include "common/protocol/huella_lenta.h"`, después `<string>` y `<mbedtls/platform_util.h>`, y el namespace `ventrik::protocolo`.

## Qué no hacer

- Nada de comentarios. Nada de memcpy.
- No registrar nada (el código y la huella lenta son secretos).
- Nada de hilos ni de cachés.
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX.
- Devolvé `src/common/protocol/huella_lenta.cpp` entero.
