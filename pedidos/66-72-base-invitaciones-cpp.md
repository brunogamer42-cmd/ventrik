# Pedido 66-72: `src/server/base_invitaciones.cpp`, se va la `huellas_lentas` de dos argumentos

Archivo que ya existe: devolvelo entero, con solo este cambio. No toques nada más.

Borrá entera esta función (ya nadie la usa; su declaración en `base.h` se borra en otro pedido):
```cpp
std::vector<HuellaLentaGuardada> Base::huellas_lentas(const cifrado::Huella::Bytes&, std::uint64_t ahora_ms) {
  return huellas_lentas(ahora_ms);
}
```

Reglas: sin comentarios; no cambies ninguna otra línea.
