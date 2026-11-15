# Pedido 66-04: control de voz en `src/common/protocol/relay.cpp`

Archivo: `src/common/protocol/relay.cpp`. Se agregan dos funciones nuevas, después de `leer_control_udp`. Nada más cambia.

`relay.h` ya declara:

```cpp
constexpr std::size_t kBytesControlDeVoz = kBytesNumeroDeVoz + 2 + kBytesValorDeSaludo;
std::vector<std::uint8_t> armar_control_de_voz(std::uint64_t numero, const ControlUdp& control);
std::optional<ControlUdp> leer_control_de_voz(gsl::span<const std::uint8_t> resto);
```

`ControlUdp` es `{TipoDeControlUdp tipo; std::array<std::uint8_t, kBytesValorDeSaludo> valor;}` y `TipoDeControlUdp` es `{testigo = 1, ida_y_vuelta = 2, eco = 3, aviso = 4, prueba = 5}`.

## Formato

42 bytes: `[u64 número, little-endian][0x00][u8 tipo][32 B valor]`. El 0x00 lo separa de un registro DTLS (que empieza con 20..25).

## `armar_control_de_voz(numero, control)`

- Si `numero == 0`, o `control.tipo` no es `ida_y_vuelta` ni `eco`: devuelve vector vacío.
- Si no, arma con el `Escritor` de `common/protocol/bytes.h`: `escribir_u64(numero)`, `escribir_u8(0)`, `escribir_u8(tipo)`, `escribir_bytes(control.valor)`. Si `!escritor.ok()`, vacío. Si no, `std::move(escritor).soltar()`.

## `leer_control_de_voz(resto)`

`resto` es lo que queda después de los 8 bytes del número (lo que da `separar_numero`).

- Si `resto.size() != kBytesControlDeVoz - kBytesNumeroDeVoz` (34): nullopt.
- Con el `Lector`: `leer_u8()` tiene que dar 0; `leer_u8()` da el tipo, que tiene que ser `ida_y_vuelta` (2) o `eco` (3); `leer_bytes(kBytesValorDeSaludo)` da el valor. Si algo falla (`!lector.ok()`, primer byte distinto de 0, otro tipo): nullopt.
- Devuelve `ControlUdp{tipo, valor}` copiando el valor con `std::copy` al array.

## Qué no hacer

- Nada de comentarios. Nada de memcpy. No tocar las otras funciones del archivo.
- No registrar nada.
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX.
- Devolvé `src/common/protocol/relay.cpp` entero.
