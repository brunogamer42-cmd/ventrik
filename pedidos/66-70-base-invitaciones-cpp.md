# Pedido 66-70: `src/server/base_invitaciones.cpp`, huellas lentas de todas las invitaciones activas, con su prueba

Archivo que ya existe: devolvelo entero, con solo estos cambios. No toques nada más.

`server/base.h` ya declara en `class Base` las dos:
```cpp
  std::vector<HuellaLentaGuardada> huellas_lentas(const cifrado::Huella::Bytes& relay, std::uint64_t ahora_ms);
  std::vector<HuellaLentaGuardada> huellas_lentas(std::uint64_t ahora_ms);
```
y `HuellaLentaGuardada` tiene `huella_lenta`, `vence_ms` y `prueba` (`std::array<std::uint8_t, protocolo::kBytesPruebaLenta>`). La columna `relay_lenta` ya no existe; ahora está `prueba_lenta BLOB`.

1. `kSelectHuellasLentas` pasa a ser:
```cpp
const std::string kSelectHuellasLentas =
    std::string("SELECT huella_lenta, prueba_lenta, vence FROM invitaciones WHERE length(huella_lenta) = 32 AND"
                " length(prueba_lenta) = 32 AND (") +
    kActiva + ") ORDER BY creada DESC, id DESC LIMIT ?2";
```
(`kActiva` usa `?1`, la hora.)
2. La función de un argumento `Base::huellas_lentas(std::uint64_t ahora_ms)` hace lo mismo que hace hoy la de dos, con estos cambios: sin `.bytes(2, relay)`; el tope va en el parámetro 2 (`.entero(2, static_cast<std::int64_t>(protocolo::kMaximoInvitaciones))`); lee la columna 0 en `h.huella_lenta`, la columna 1 en `h.prueba` (si alguna de las dos no se lee, `continue`) y la columna 2 como `vence`.
3. La de dos argumentos queda solo así (se borra en otro pedido):
```cpp
std::vector<HuellaLentaGuardada> Base::huellas_lentas(const cifrado::Huella::Bytes&, std::uint64_t ahora_ms) {
  return huellas_lentas(ahora_ms);
}
```

Reglas: sin comentarios; nada de memcpy; no cambies includes ni otras funciones.
