# Pedido 66-62: `src/relay/codigos.h`, el relay guarda la prueba de cada código

Archivo que ya existe: devolvelo entero, con solo estos cambios. No toques nada más.

1. Después de `using HuellaLenta = std::array<std::uint8_t, protocolo::kBytesHuellaLenta>;` agregá:
```cpp
using PruebaLenta = std::array<std::uint8_t, protocolo::kBytesPruebaLenta>;
```
2. En la parte pública de `class Codigos`, después de la declaración de `buscar`, agregá:
```cpp
  PruebaLenta prueba_de(const HuellaLenta& huella_lenta) const;
```
3. En `struct Codigo` (privado), después de `std::uint64_t vence_ms = 0;`, agregá:
```cpp
    PruebaLenta prueba{};
```

`protocolo::kBytesPruebaLenta` (32) ya está en `common/protocol/relay.h`, que este archivo incluye. `prueba_de` la define `codigos.cpp` en otro pedido.

Reglas: sin comentarios; no cambies includes ni ninguna otra declaración.
