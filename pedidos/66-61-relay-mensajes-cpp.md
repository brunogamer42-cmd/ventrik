# Pedido 66-61: `src/common/protocol/relay_mensajes.cpp`, la prueba viaja al anotar y al encontrar un código

Archivo que ya existe: devolvelo entero, con solo estos cambios. No toques nada más.

`relay.h` ya tiene `std::array<std::uint8_t, kBytesPruebaLenta> prueba{};` al final de `RelayAnotarCodigo` (después de `vence_ms`) y de `RelayCodigo` (después de `huella_servidor`).

1. `escribir(Escritor&, const RelayAnotarCodigo&)`: después de `escritor.escribir_u64(mensaje.vence_ms);` agregá
```cpp
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(mensaje.prueba));
```
2. `leer(Lector&, RelayAnotarCodigo&)`: después de `mensaje.vence_ms = lector.leer_u64();` agregá
```cpp
  leer_fijos(lector, mensaje.prueba);
```
3. `escribir(Escritor&, const RelayCodigo&)`: después de la línea que escribe `huella_servidor`, agregá la misma línea que en el punto 1.
4. `leer(Lector&, RelayCodigo&)`: después de `leer_fijos(lector, mensaje.huella_servidor);` agregá
```cpp
  leer_fijos(lector, mensaje.prueba);
```

Así `RelayAnotarCodigo` mide 72 bytes exactos (32 búsqueda + 8 vence + 32 prueba) y `RelayCodigo` 64 (32 huella + 32 prueba). El lector común ya rechaza lo que sobre o falte.

Reglas: sin comentarios; nada de memcpy; no cambies includes ni ningún otro mensaje.
