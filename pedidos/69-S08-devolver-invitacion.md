# Pedido 69-S08: devolver un uso de invitación cuando la entrada no se completó

Archivo a devolver entero: `src/server/base_invitaciones_uso.cpp`. `base.h` ya declara en `class Base`:
`bool devolver_invitacion(std::uint32_t id, const ClaveDeUsuario& quien);`

## Qué cambiar (solo esto)

1. Agregar al final del archivo (dentro del namespace, después de `borrar_invitaciones_vencidas`) la definición de `bool Base::devolver_invitacion(std::uint32_t id, const ClaveDeUsuario& quien)`, que deshace exactamente lo que `usar_invitacion` hizo para esa persona, todo en una transacción como las otras funciones del archivo:
   - `if (!es_su_hilo() || !correr(Sentencia::marcar)) { return false; }`
   - `UPDATE invitaciones SET usos = usos - 1, anulada = IIF(un_solo_uso <> 0, 0, anulada) WHERE id = ?1 AND usos > 0`, con `?1` = `id` (como `std::int64_t`). Tiene que cambiar exactamente una fila (`sqlite3_changes(base_) == 1`).
   - Si salió bien: `DELETE FROM usos_de_invitaciones WHERE rowid = (SELECT MAX(rowid) FROM usos_de_invitaciones WHERE invitacion = ?1 AND usuario = ?2)`, con `?2` = `quien` (`.bytes(2, quien)`, como en el INSERT de `usar_invitacion`). Tiene que dar `SQLITE_DONE`.
   - Si algo falló: `correr(Sentencia::volver); correr(Sentencia::soltar); return false;`. Si todo salió bien y `correr(Sentencia::soltar)` también, `return true` (si `soltar` falla, volver y soltar y `false`, como en `borrar_invitaciones_vencidas`).
   - Usar `Consulta` como el resto del archivo, cada una en su propio bloque `{ }`.

## Qué no hacer
- No tocar ninguna otra función del archivo.
- Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete. Nada al registro.

## Prueba
`tests/prueba_servidor_invitaciones.cpp`: los casos «Invitaciones: *» tienen que seguir pasando (la prueba de la devolución, «Filtro69S09…», pasa recién con el pedido de `servidor.cpp` que la usa).
