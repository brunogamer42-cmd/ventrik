# Pedido 66-18: esquema 10 de la base en `src/server/base.cpp`

Archivo: `src/server/base.cpp`. Solo cambia lo que se nombra acá; lo demás queda letra por letra.

## Cambios

1. `constexpr int kVersionEsquema = 9;` pasa a `= 10;`.

2. En `kEsquema`, la tabla `invitaciones` suma dos columnas al final. El final de esa sentencia, que hoy es

```
" un_solo_uso INTEGER NOT NULL, anulada INTEGER NOT NULL DEFAULT 0);"
```

pasa a ser EXACTAMENTE esto (mismo espaciado y mismas comas: la revisión del respaldo compara este texto con el que deja la migración de una base 9):

```
" un_solo_uso INTEGER NOT NULL, anulada INTEGER NOT NULL DEFAULT 0, huella_lenta BLOB, relay_lenta BLOB);"
```

3. Una constante nueva justo después de `kMigrarA8`, con el mismo estilo:

```cpp
const char kMigrarA10[] =
    "BEGIN;"
    "ALTER TABLE invitaciones ADD COLUMN huella_lenta BLOB;"
    "ALTER TABLE invitaciones ADD COLUMN relay_lenta BLOB;"
    "PRAGMA user_version=10;"
    "COMMIT;";
```

4. En `Base::abrir`, en la cadena de condiciones que hoy termina en
`(guardada >= 1 && guardada < 8 && !ejecutar(abierta, kMigrarA8)) || !ejecutar(abierta, "PRAGMA user_version=9")`:
   - se agrega, después de la de `kMigrarA8`, `(guardada == 9 && !ejecutar(abierta, kMigrarA10)) ||`;
   - el final pasa a `!ejecutar(abierta, "PRAGMA user_version=10")`.

   Tiene que ser `guardada == 9` y no `guardada < 10`: la tabla `invitaciones` nació en la versión 9. En una base de la 1 a la 8 la crea `kEsquema` (`CREATE TABLE IF NOT EXISTS`) ya con las dos columnas nuevas, y un `ALTER TABLE ... ADD COLUMN` repetido falla.

## Bordes

- Una base nueva (user_version 0) queda en 10 con las 14 columnas de `invitaciones`.
- Una base 9 queda en 10 con `huella_lenta` y `relay_lenta` en NULL en las filas que tenía.
- Una base 11 o más no se abre (ya lo hace `guardada > kVersionEsquema`).

## Qué no hacer

- Nada de comentarios. No toques otras tablas, ni `kMigrarDe1`/`kMigrarA5`/`kMigrarA8`, ni otras funciones.
- No toques `respaldo.cpp` ni `mudanza.cpp` (no tienen el 9 escrito).
- Devolvé `src/server/base.cpp` entero.
