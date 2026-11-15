# Pedido 66-79: `src/server/invitaciones.cpp`, se va la `sumar_huella_lenta` de tres argumentos

Archivo que ya existe: devolvelo entero, con solo este cambio. No toques nada más.

Borrá entera la función `void sumar_huella_lenta(InvitacionNueva& nueva, const protocolo::CodigoCorto& codigo, const protocolo::ConfigDeRed& red)` (la que usa `red.relays.front().huella` y `relay_lenta`). Ya nadie la usa; queda solo la de cuatro argumentos, que no se toca.

Reglas: sin comentarios; no cambies ninguna otra línea.
