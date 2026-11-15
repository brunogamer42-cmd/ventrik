# Pedido 66-41: `src/server/archivos.h`, sacar `Abierta::ip`

Archivo grande que ya existe: cambiá solo esto, con un bloque BUSCAR/REEMPLAZAR. No toques nada más.

Ya nadie escribe ni lee la IP de una conexión de archivos abierta (puede llegar por el relay).

1. En `struct Abierta` (privada de `class Archivos`, la que empieza con `std::uint32_t id = 0;` y `std::uint32_t control = 0;`), borrá solo el campo `IpDeTope ip{};`. Ojo: hay otro `IpDeTope ip{};` en `struct Conexion` (dentro de `class Puesto`) y ese queda igual.

Reglas: sin comentarios; no cambies includes ni ningún otro campo o función.
