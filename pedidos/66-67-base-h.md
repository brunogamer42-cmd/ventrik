# Pedido 66-67: `src/server/base.h`, guardar la prueba del código corto y leer las huellas lentas sin relay

Archivo que ya existe: devolvelo entero, con solo estos cambios. No toques nada más (lo viejo se borra en otro pedido).

1. En `struct InvitacionNueva`, después de `cifrado::Huella::Bytes relay_lenta{};`, agregá:
```cpp
  std::array<std::uint8_t, protocolo::kBytesPruebaLenta> prueba_lenta{};
```
2. En `struct HuellaLentaGuardada`, después de `std::uint64_t vence_ms = 0;`, agregá:
```cpp
  std::array<std::uint8_t, protocolo::kBytesPruebaLenta> prueba{};
```
3. En `class Base`, justo después de la declaración `std::vector<HuellaLentaGuardada> huellas_lentas(const cifrado::Huella::Bytes& relay, std::uint64_t ahora_ms);`, agregá:
```cpp
  std::vector<HuellaLentaGuardada> huellas_lentas(std::uint64_t ahora_ms);
```

`protocolo::kBytesPruebaLenta` (32) ya llega por `common/protocol/relay.h`, igual que `kBytesHuellaLenta`. La nueva `huellas_lentas` la define `base_invitaciones.cpp` en otro pedido.

Reglas: sin comentarios; no cambies includes ni ninguna otra declaración.
