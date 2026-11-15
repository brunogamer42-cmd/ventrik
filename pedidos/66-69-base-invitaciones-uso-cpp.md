# Pedido 66-69: `src/server/base_invitaciones_uso.cpp`, guardar la prueba en vez del relay

Archivo que ya existe: devolvelo entero, con solo estos cambios. No toques nada más.

En `Base::crear_invitacion`, el `INSERT INTO invitaciones(...)`:
1. En la lista de columnas, `relay_lenta` pasa a ser `prueba_lenta` (los parámetros siguen siendo `?1` a `?11`).
2. Dentro de `if (nueva.huella_lenta) { ... }`, `c.bytes(11, nueva.relay_lenta);` pasa a ser `c.bytes(11, nueva.prueba_lenta);`.

`InvitacionNueva::prueba_lenta` (`std::array<std::uint8_t, protocolo::kBytesPruebaLenta>`) ya existe en `server/base.h`, y la tabla ya tiene la columna `prueba_lenta BLOB`.

Reglas: sin comentarios; no cambies ninguna otra línea.
