# 67-14: preguntarle al relay la IP pública y si el puerto se ve desde internet (src/client/probar_desde_internet.cpp, nuevo)

Devolvé `src/client/probar_desde_internet.cpp` entero. Es nuevo y tiene **solo** `probar_desde_internet` (la clase `PruebaEnCurso` va en otro archivo; no la definas acá). Seguí el molde de `buscar_codigo` en `src/client/codigo_por_relay.cpp` (te lo paso de contexto): misma forma de resolver, conectar, armar la `relay::ConexionDeConsulta`, exigir la huella, avanzar, leer marcos y esperar.

## Includes
`"client/probar_desde_internet.h"`, después `<chrono>`, `<optional>`, `<utility>`, `<vector>`, y después `"common/cifrado/tls.h"`, `"common/protocol/relay.h"`, `"relay/consulta.h"`. Todo en `namespace ventrik::cliente {`.

## `probar_desde_internet(relay, puerto, abrir, plazo, cancelar)`
Arma un `PruebaDesdeInternet resultado;` y lo va llenando. Una lambda `con(Alcance alcance)` pone `resultado.alcance = alcance` y devuelve `resultado`. **Cada salida es una sola línea** `return con(Alcance::...);` (por ejemplo `if (!config) return con(Alcance::sin_relay);`), así se conservan `ip_publica` y `upnp` si ya se tenían. **El archivo entero no puede pasar de 130 líneas**: nada de bloques de tres líneas para cada falla.
1. Una lambda `cortado()` que da verdadero si `cancelar` no es nulo y `red::esperar(*cancelar, true, false, std::chrono::milliseconds(0)) == red::Espera::lista`. Si `cortado()` al empezar → sin_relay.
2. Destinos, límite, `red::conectar_a_alguna(destinos, plazo, cancelar)`, `cifrado::ConfigTls::para_programa()`, `relay::ConexionDeConsulta consulta(...)` y `consulta.exigir_huella(cifrado::Huella(relay.huella))`: igual que `buscar_codigo`; si algo falla → sin_relay.
3. Bucle como en `buscar_codigo`, con `bool mando = false;` al principio de cada vuelta (en lugar de `recien_cifrada`). **Importante:** después de **cada** `consulta.mandar(...)` hay que poner `mando = true`, porque el mensaje recién sale en el próximo `consulta.avanzar`; si se espera en el socket sin volver a avanzar, el relay nunca lo recibe y se agota el plazo (eso pasaba con `RelayProbar`). Al `Avance::cifrada_recien`: si `!consulta.huella_confirmada()` → sin_relay; si no, `consulta.mandar(protocolo::RelayPedirIp{})` y `mando = true`.
4. Por cada marco (`tipo = static_cast<protocolo::TipoMensaje>(marco.tipo)`, leído con `protocolo::leer_mensaje<T>(gsl::span<const std::uint8_t>(marco.cuerpo))`; si la lectura falla → sin_relay):
   - `relay_ip` → `resultado.ip_publica = mensaje->ip`. Si `puerto == 0`: devolver `resultado` con `alcance = Alcance::sin_probar`. Si no: `consulta.mandar(protocolo::RelayPedirPrueba{puerto, true, true})` y `mando = true`.
   - `relay_numero_de_prueba` → `const auto estado = abrir(mensaje->numero, conectado_destino)` (guardá `conectado->destino` en una variable antes de mover el socket). Si `!estado` → devolver con `alcance = Alcance::no_se_abrio`. Si no: `resultado.upnp = *estado`, `consulta.mandar(protocolo::RelayProbar{})` y `mando = true`.
   - `relay_resultado_de_prueba` → con `tcp` y `udp` del mensaje: los dos `ResultadoDePrueba::anda` → `responde`; si alguno es `misma_red` → `misma_red`; si alguno es `demasiadas` → `demasiadas`; si no → `no_responde`. Devolver.
   - `relay_negado` → sin_relay. Cualquier otro tipo (llega `relay_desafio` apenas se cifra, y también `ping`) se ignora.
5. Después de los marcos, como en `buscar_codigo`: `Avance::cortar` → sin_relay; vencido el límite → sin_relay; `continue` si `mando || consulta.datos_guardados()`; si no, `red::esperar(consulta.socket(), true, consulta.quiere_escribir(), falta, cancelar)`: si da `error` → sin_relay; después de esperar, si `cortado()` → sin_relay.
6. `abrir` se llama a lo sumo una vez.

## Reglas
Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete. No inventes funciones: usá solo las que usa `codigo_por_relay.cpp` y las de arriba. Nada de hilos acá.

## Prueba
`tests/prueba_hostear_red.cpp`: «Probar desde internet*» (usa el relay de prueba y el `ventrik_servidor.exe` de verdad).
