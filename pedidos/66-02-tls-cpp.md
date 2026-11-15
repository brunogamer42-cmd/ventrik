# Pedido 66-02: `SesionTls::reiniciar(otro, numero)` en `src/common/cifrado/tls.cpp`

Archivo: `src/common/cifrado/tls.cpp`. `tls.h` ya declara las dos:

```cpp
bool reiniciar(const red::Direccion& otro);
bool reiniciar(const red::Direccion& otro, std::uint64_t numero);
```

## Qué cambia

Hoy existe solo `bool SesionTls::reiniciar(const red::Direccion& otro)`, que arma una identidad de transporte de 18 bytes (16 de `red::clave_de_ip(otro)` y 2 del puerto, el alto primero) y se la pasa a `mbedtls_ssl_set_client_transport_id` cuando la configuración es de servidor.

1. Ese cuerpo pasa a ser el de `bool SesionTls::reiniciar(const red::Direccion& otro, std::uint64_t numero)`, con un solo cambio: la identidad de transporte tiene 26 bytes. Los primeros 18 son los de hoy, en el mismo orden; los 8 siguientes son `numero` en little-endian (byte 18 = `numero & 0xFF`, byte 19 = `(numero >> 8) & 0xFF`, …, byte 25 = `numero >> 56`). Usar `std::array<unsigned char, 26>` y un bucle corto de 8 vueltas con desplazamientos; nada de memcpy.
2. `bool SesionTls::reiniciar(const red::Direccion& otro)` queda de una línea: `return reiniciar(otro, 0);`.
3. Todo lo demás del cuerpo queda igual: `if (!ok_) return false;`, `canal_.otro = otro; canal_.entrada = {}; a_medias_ = 0; marca_ = 0;`, el `mbedtls_ssl_session_reset` y el `set_client_transport_id` solo si el endpoint es servidor.

Con esto, un ClientHello que trae el cookie que se le dio a (dirección, número A) no pasa la verificación del cookie si la sesión se reinició con (dirección, número B): el servidor vuelve a mandar un HelloVerifyRequest.

## Qué no hacer

- Nada de comentarios. No tocar ninguna otra función del archivo ni los includes salvo que haga falta uno.
- No registrar nada (el número es secreto).
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX: cuidado con las conversiones a `unsigned char` (usar `static_cast`).
- Devolvé `src/common/cifrado/tls.cpp` entero.
