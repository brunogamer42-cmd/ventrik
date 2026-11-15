# Pedido 66-68: `src/server/base.cpp`, la columna `relay_lenta` pasa a ser `prueba_lenta`

Archivo que ya existe y es largo: devolvé solo bloques BUSCAR/FIN, uno por cambio, cada uno con la línea entera (con su sangría de 4 espacios y sus comillas), tal como está en el archivo. No toques nada más.

1. La línea entera

```
    " un_solo_uso INTEGER NOT NULL, anulada INTEGER NOT NULL DEFAULT 0, huella_lenta BLOB, relay_lenta BLOB);"
```

pasa a ser

```
    " un_solo_uso INTEGER NOT NULL, anulada INTEGER NOT NULL DEFAULT 0, huella_lenta BLOB, prueba_lenta BLOB);"
```

2. La línea entera (dentro de `kMigrarA10`)

```
    "ALTER TABLE invitaciones ADD COLUMN relay_lenta BLOB;"
```

pasa a ser

```
    "ALTER TABLE invitaciones ADD COLUMN prueba_lenta BLOB;"
```

El esquema 10 todavía no salió, así que se edita en el lugar: la versión sigue en 10 y no hay migración nueva. `kEsquema` y `kMigrarA10` ya existen en este mismo archivo: no hay nada que crear.

Reglas: sin comentarios; no cambies ninguna otra línea.
