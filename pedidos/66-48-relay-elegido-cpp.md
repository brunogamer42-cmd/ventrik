# Pedido 66-48: `src/client/relay_elegido.cpp` (nuevo), qué relay usa el programa

Archivo nuevo. Define las tres funciones de `src/client/relay_elegido.h` (ya existe), en `namespace ventrik::cliente`. Includes: `"client/relay_elegido.h"`, `<algorithm>`.

Datos que ya existen:
- `Guardados::relays` es `std::vector<protocolo::RelayConocido>` (los relays que el programa conoce, el más reciente primero).
- `protocolo::RelayConocido{std::string nombre; protocolo::Camino camino; cifrado::Huella::Bytes huella;}`.
- `ServidorGuardado::caminos.relay` es `std::optional<protocolo::RelayConocido>`.
- `Ajuste::usar_relay` y `std::uint8_t ajuste_o(const Guardados&, Ajuste, std::uint8_t de_fabrica)` (en `guardados.h`).
- `protocolo::kMaximoRelays` (8, en `caminos.h`).

## `elegir_relay(guardados, del_enlace, guardado)`
1. Si `ajuste_o(guardados, Ajuste::usar_relay, 1) == 0`, devolvé `std::nullopt` (el usuario apagó el relay).
2. El relay a usar es `*del_enlace` si viene; si no, `guardado->caminos.relay` si `guardado != nullptr` y lo tiene; si no hay ninguno, `std::nullopt`.
3. Si en `guardados.relays` hay uno con la misma `huella`, devolvé el `camino` de ese guardado (el usuario pudo haberlo corregido); si no, el `camino` del elegido.

## `relay_para_codigo(guardados)`
`guardados.relays.front()` si no está vacío; si no, `std::nullopt`. (No mira `usar_relay`: el código corto solo anda por relay.)

## `recordar_relay(guardados, relay)`
- Si ya hay uno con la misma `huella`: actualizá su `nombre` y su `camino` con los de `relay`, en el mismo lugar (no lo muevas).
- Si no: insertalo al principio.
- Después, si quedaron más de `protocolo::kMaximoRelays`, recortá el final hasta `kMaximoRelays`.
- Nunca quedan dos con la misma huella.

Reglas: sin comentarios; nada de memcpy/strcpy/sprintf/new/delete; usá `std::find_if` (o equivalentes de `<algorithm>`) en vez de bucles a mano; no registres nada.
