# Pedido 66-38: `src/server/voz.cpp`, sacar el alta vieja con IP

Archivo grande que ya existe: cambiá solo esto, con un bloque BUSCAR/REEMPLAZAR. No toques nada más.

La voz del servidor ya no guarda la IP de cada persona (la voz puede llegar por el relay). Nadie llama más a la versión de `Voz::alta` que recibe `IpDeTope`; queda solo `alta(std::uint32_t id, std::uint32_t canal, Instante ahora, const Derivar& derivar)`.

1. Borrá entera la definición de `std::optional<protocolo::ClaveVoz> Voz::alta(std::uint32_t id, IpDeTope ip, std::uint32_t canal, Instante ahora, const Derivar& derivar)` (la que hace `baja(id);`, llama a la otra `alta` y después `buscar(id)->ip = ip;`), con la línea en blanco que la sigue. La otra `alta` (sin IP) queda igual.

Reglas: sin comentarios; no cambies includes ni ninguna otra función; nada de memcpy/strcpy/sprintf/new/delete; la declaración en voz.h se borra en otro pedido, no hace falta tocarla.
