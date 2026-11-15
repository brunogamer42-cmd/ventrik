# Pedido 66-60: `src/common/protocol/relay.h`, la prueba de que el código corto es del servidor

Archivo que ya existe: devolvelo entero, con solo estos cambios. No toques nada más.

1. Después de `constexpr std::size_t kBytesHuellaLenta = 32;` agregá:
```cpp
constexpr std::size_t kBytesPruebaLenta = 32;
```
2. En `struct RelayAnotarCodigo`, después de `std::uint64_t vence_ms = 0;`, agregá:
```cpp
  std::array<std::uint8_t, kBytesPruebaLenta> prueba{};
```
3. En `struct RelayCodigo`, después de `cifrado::Huella::Bytes huella_servidor{};`, agregá:
```cpp
  std::array<std::uint8_t, kBytesPruebaLenta> prueba{};
```

El servidor manda la prueba al anotar un código y el relay la devuelve al encontrarlo; el lector y el escritor los cambia otro pedido.

Reglas: sin comentarios; no cambies includes ni ninguna otra declaración.
