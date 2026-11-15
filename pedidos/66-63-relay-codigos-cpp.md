# Pedido 66-63: `src/relay/codigos.cpp`, guardar y devolver la prueba de cada código

Archivo que ya existe: devolvelo entero, con solo estos cambios. No toques nada más.

`codigos.h` ya declara `using PruebaLenta = std::array<std::uint8_t, protocolo::kBytesPruebaLenta>;`, el miembro `PruebaLenta prueba{};` al final de `struct Codigo` (después de `vence_ms`) y la función pública `PruebaLenta prueba_de(const HuellaLenta& huella_lenta) const;`. `protocolo::RelayAnotarCodigo` ya trae `std::array<std::uint8_t, protocolo::kBytesPruebaLenta> prueba`.

1. En `Codigos::anotar`, cuando el código ya existe y es del mismo servidor, junto a `it->second.vence_ms = vence;` guardá también `it->second.prueba = pedido.prueba;`.
2. En `Codigos::anotar`, el código nuevo se guarda con su prueba: `codigos_.emplace(pedido.huella_lenta, Codigo{servidor, vence, pedido.prueba});`.
3. Agregá al final del namespace (después de `Codigos::buscar`):
```cpp
PruebaLenta Codigos::prueba_de(const HuellaLenta& huella_lenta) const {
  const auto it = codigos_.find(huella_lenta);
  return it == codigos_.end() ? PruebaLenta{} : it->second.prueba;
}
```

Un servidor distinto nunca cambia la prueba de un código ajeno (eso ya lo impide el `return false` de hoy).

Reglas: sin comentarios; nada de memcpy; no cambies includes ni otras funciones.
