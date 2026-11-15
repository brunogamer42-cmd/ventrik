# Pedido 66-66: `src/common/protocol/huella_lenta.cpp`, Argon2id de 64 bytes con sal fija y la prueba HMAC

Archivo que ya existe: devolvelo entero. La función `huella_lenta` de dos argumentos queda exactamente como está (se borra en otro pedido); agregá después de ella lo siguiente.

`huella_lenta.h` ya declara (namespace `ventrik::protocolo`):
```cpp
using PruebaLenta = std::array<std::uint8_t, kBytesPruebaLenta>;
struct CodigoLento {
  std::array<std::uint8_t, kBytesHuellaLenta> busqueda{};
  PruebaLenta clave{};
  ~CodigoLento() { cifrado::borrar(clave); }
};
std::optional<CodigoLento> huella_lenta(const CodigoCorto& codigo);
std::optional<PruebaLenta> prueba_lenta(const PruebaLenta& clave, const cifrado::Huella::Bytes& huella_servidor);
bool prueba_lenta_valida(const CodigoLento& lento, const cifrado::Huella::Bytes& huella_servidor,
                         const PruebaLenta& prueba);
```
Ya incluye `common/cifrado/secreto.h` (`cifrado::borrar(gsl::span<std::uint8_t>)`) y `common/cifrado/sobre.h` (`bool cifrado::derivar_argon2(std::string_view, gsl::span<const std::uint8_t> sal, const Argon2&, gsl::span<std::uint8_t> salida)`).

1. `huella_lenta(codigo)`:
   - `std::string texto = codigo_a_texto(codigo);` si está vacío, `std::nullopt`.
   - Sal fija: los bytes ASCII de `ventrik-codigo-corto-1` (22 bytes, sin el cero final), en una constante `constexpr char kSalCodigoCorto[] = "ventrik-codigo-corto-1";` dentro de un namespace anónimo; el span se arma con `reinterpret_cast<const std::uint8_t*>(kSalCodigoCorto)` y `sizeof(kSalCodigoCorto) - 1`.
   - Salida de `kBytesHuellaLenta + kBytesPruebaLenta` (64) bytes en un `std::array` local, con `kArgon2HuellaLenta`.
   - Borrar el texto con `mbedtls_platform_zeroize(texto.data(), texto.size())` siempre.
   - Si salió bien: bytes 0-31 a `busqueda`, bytes 32-63 a `clave` (con `std::copy_n`, nada de memcpy).
   - Borrar la salida local con `cifrado::borrar` siempre, salga bien o mal.
2. `prueba_lenta(clave, huella_servidor)`: HMAC-SHA256 con `mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), clave.data(), clave.size(), huella_servidor.data(), huella_servidor.size(), salida.data())`; si la info es nula o da distinto de 0, `std::nullopt`.
3. `prueba_lenta_valida(lento, huella_servidor, prueba)`: calcula `prueba_lenta(lento.clave, huella_servidor)`; verdadero solo si salió y `mbedtls_ct_memcmp(esperada.data(), prueba.data(), prueba.size()) == 0`.

Includes a sumar: `<algorithm>` y `<mbedtls/md.h>`. El de `<mbedtls/constant_time.h>` va envuelto en `extern "C" {` ... `}` (ese encabezado de Mbed TLS no lo hace solo; sin eso el enlazador busca un nombre de C++ que no existe), igual que en `src/common/cifrado/huella.cpp`. Prohibido definir `mbedtls_ct_memcmp` ni ninguna otra función de Mbed TLS en este archivo: se usa la de la biblioteca.

Reglas: sin comentarios; nada de memcpy, strcpy ni new/delete; solo funciones que existan en Windows XP; C++17 que compile en VS 2017.
