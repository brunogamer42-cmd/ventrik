# Pedido 66-19a: `crear_invitacion` guarda la huella lenta, en `src/server/base_invitaciones_uso.cpp`

Archivo: `src/server/base_invitaciones_uso.cpp`. Solo cambia `Base::crear_invitacion`; lo demás queda letra por letra.

`InvitacionNueva` (server/base.h) ya tiene:

```cpp
  std::optional<std::array<std::uint8_t, protocolo::kBytesHuellaLenta>> huella_lenta;
  cifrado::Huella::Bytes relay_lenta{};
```

y la tabla `invitaciones` ya tiene las columnas `huella_lenta BLOB` y `relay_lenta BLOB` (pueden ser NULL).

## Cambio

En el `INSERT INTO invitaciones(...)` de `crear_invitacion`:
- la lista de columnas suma al final `, huella_lenta, relay_lenta` y los valores suman `, ?10, ?11`;
- si `nueva.huella_lenta` tiene valor: `c.bytes(10, *nueva.huella_lenta)` y `c.bytes(11, nueva.relay_lenta)`;
- si no tiene valor, no se enlazan `?10` ni `?11` (quedan NULL, las dos). Nunca se guarda `relay_lenta` sin `huella_lenta`.

Usá el `Consulta::bytes(int, gsl::span<const std::uint8_t>)` de server/consulta.h, igual que con `nueva.codigo`.

## Qué no hacer

- Nada de comentarios. No cambies las comprobaciones, el `marcar`/`soltar`/`volver` ni las otras funciones.
- Nunca registres ni escribas en ningún lado la huella lenta (es secreta).
- Devolvé `src/server/base_invitaciones_uso.cpp` entero.
