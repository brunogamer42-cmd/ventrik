# Pedido 66-39: `src/server/voz.h`, sacar lo que quedaba de la IP

Archivo que ya existe: cambiá solo esto, con bloques BUSCAR/REEMPLAZAR. No toques nada más.

La voz del servidor ya no guarda la IP de cada persona (la voz puede llegar por el relay). La definición de la `alta` con IP ya se borró de voz.cpp y nadie usa estos campos.

1. En `struct OpcionesVoz`, borrá la línea `std::size_t pendientes_por_ip = 4;`.
2. En `class Voz`, borrá la declaración `std::optional<protocolo::ClaveVoz> alta(std::uint32_t id, IpDeTope ip, std::uint32_t canal, Instante ahora, const Derivar& derivar);` (ocupa dos líneas). La otra `alta(std::uint32_t id, std::uint32_t canal, Instante ahora, const Derivar& derivar)` queda igual.
3. En `struct Persona` (privada de `Voz`), borrá el campo `IpDeTope ip{};`.

Reglas: sin comentarios; no cambies includes ni ningún otro campo o función.
