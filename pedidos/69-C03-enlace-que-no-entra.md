# Pedido 69-C03: un enlace de invitación que no entra saca los últimos caminos directos

Archivo a devolver entero: `src/common/protocol/enlaces.cpp`. No cambia `caminos.h` ni ninguna firma pública.

## Problema
`std::string armar_enlace(const EnlaceDeInvitacion& enlace)` devuelve "" cuando el texto pasa de `kMaximoLargoDeEnlace` (1024). Con varios caminos de tipo nombre largos (hasta 253 bytes cada uno) y un relay, quien pulsa «Invitar gente» recibe un enlace vacío.

## Qué cambiar (solo esto)
- Mover el armado actual a una función `static` del archivo que reciba los caminos aparte, por ejemplo
  `static std::string armar_invitacion(const EnlaceDeInvitacion& enlace, const Caminos& caminos)`, que hace exactamente lo de hoy (versión, secreto, huella, `escribir_caminos(escritor, caminos)`, base32, prefijo `ventrik://invitar/`, borrar con `cifrado::borrar` y `borrar_texto` lo intermedio) y devuelve "" si el escritor falla o si el texto pasa de `kMaximoLargoDeEnlace` (borrando el texto con `borrar_texto` como hoy).
- `armar_enlace(const EnlaceDeInvitacion& enlace)`:
  - Si no hay directos ni relay, "" (como hoy).
  - Copia `enlace.caminos` y prueba con la copia; mientras salga "" por largo y queden directos, saca el ÚLTIMO directo (`pop_back`) y vuelve a probar. El relay nunca se saca. Si la copia se queda sin directos y sin relay, "".
  - Si el escritor falla por otro motivo (camino inválido, más de `kMaximoCaminosDirectos`, nombre de host inválido), devuelve "" sin sacar caminos: distinguir el fallo del escritor del exceso de largo (por ejemplo, que la función static devuelva `std::optional<std::string>`: `std::nullopt` si el escritor falló y "" si no entra; o un booleano de salida). Elegí la forma más corta.
  - Los directos que quedan conservan su orden.
- Nada más cambia: `armar_enlace(const EnlaceDeRelay&)`, `armar_enlace(const EnlaceCorto&)`, `leer_enlace` y lo demás quedan iguales.

## Qué no hacer
- Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete. Borrar siempre el secreto de lo intermedio (bytes y textos) como hace el código actual.
- No agregar ni cambiar textos visibles.

## Prueba
`tests/prueba_enlaces.cpp`, caso «Un enlace con caminos de más deja los primeros directos que entran y el relay…», más los de enlaces que ya existían.
