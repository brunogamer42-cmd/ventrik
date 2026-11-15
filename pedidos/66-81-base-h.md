# Pedido 66-81: `src/server/base.h`, se van el relay de la huella lenta y la búsqueda por relay

Archivo que ya existe: devolvelo entero, con solo estos cambios. No toques nada más.

1. En `struct InvitacionNueva`, borrá la línea `cifrado::Huella::Bytes relay_lenta{};`.
2. En `class Base`, borrá la declaración `std::vector<HuellaLentaGuardada> huellas_lentas(const cifrado::Huella::Bytes& relay, std::uint64_t ahora_ms);` (queda la de un argumento, `huellas_lentas(std::uint64_t ahora_ms)`).

Ya nadie usa ninguna de las dos.

Reglas: sin comentarios; no cambies includes ni ninguna otra línea.
