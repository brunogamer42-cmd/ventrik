# Pedido 66-50: `src/client/codigo_por_relay.cpp` (nuevo), buscar un código corto en el relay

Archivo nuevo. Define `buscar_codigo`, ya declarada en `src/client/codigo_por_relay.h`, en `namespace ventrik::cliente`:

```cpp
CodigoEncontrado buscar_codigo(const protocolo::RelayConocido& relay, const protocolo::CodigoCorto& codigo,
                               std::chrono::milliseconds plazo, const red::Socket* cancelar);
```

Includes: `"client/codigo_por_relay.h"`, `"common/cifrado/secreto.h"` (declara `inline void cifrado::borrar(gsl::span<std::uint8_t>)`), `"common/cifrado/tls.h"`, `"common/protocol/huella_lenta.h"`, `"common/protocol/relay.h"`, `"relay/consulta.h"`, y los de std que uses.

## Qué hace
El código corto de una invitación (8 letras) no lleva la dirección del servidor: el relay la guarda. El programa le pregunta al relay por la "huella lenta" del código y el relay contesta con la huella del servidor, o con que no lo tiene. Es bloqueante; corre dentro del hilo de la sesión (no abras hilos).

1. `auto lenta = protocolo::huella_lenta(codigo, relay.huella);` Si es nullopt, `sin_relay`.
2. Destinos: si `relay.camino.tipo == protocolo::TipoDeCamino::nombre`, `red::resolver(relay.camino.nombre, relay.camino.direccion.puerto)`; si no, `{relay.camino.direccion}`. Vacío → `sin_relay`.
3. `const auto limite = std::chrono::steady_clock::now() + plazo;` y `red::conectar_a_alguna(destinos, plazo, cancelar)`. Si no conecta, `sin_relay`.
4. `auto config = cifrado::ConfigTls::para_programa();` (nullptr → `sin_relay`). Tiene que vivir más que la consulta: declarala antes.
   `relay::ConexionDeConsulta consulta(std::move(conectado->socket), conectado->destino, *config, limite);`
   `if (!consulta.exigir_huella(cifrado::Huella(relay.huella)))` → `sin_relay`.
5. Bucle hasta tener respuesta o hasta `limite`:
   - `std::vector<protocolo::Marco> marcos; const auto avance = consulta.avanzar(std::chrono::steady_clock::now(), marcos);`
   - Si `avance == relay::ConexionDeConsulta::Avance::cifrada_recien`: si `!consulta.huella_confirmada()` → `sin_relay`; si no, `consulta.mandar(protocolo::RelayBuscarCodigo{*lenta});` y volvé a llamar a `avanzar` en la vuelta siguiente sin esperar.
   - Por cada marco, `const auto tipo = static_cast<protocolo::TipoMensaje>(marco.tipo);`:
     - `protocolo::TipoMensaje::relay_codigo`: `protocolo::leer_mensaje<protocolo::RelayCodigo>(gsl::span<const std::uint8_t>(marco.cuerpo))`; si sale, `encontrado` con `huella_servidor = m->huella_servidor`; si no se puede leer, `sin_relay`.
     - `protocolo::TipoMensaje::relay_negado`: `leer_mensaje<protocolo::RelayNegado>`; si `m->pedido == protocolo::TipoMensaje::relay_buscar_codigo && m->motivo == protocolo::MotivoRelay::no_esta`, `no_esta`; cualquier otro, `sin_relay`.
     - `protocolo::TipoMensaje::ping` y `protocolo::TipoMensaje::pong`: se ignoran. Cualquier otro tipo: `sin_relay`.
   - Si `avance == Avance::cortar` → `sin_relay`.
   - Si no hubo respuesta: si `consulta.datos_guardados()`, seguí sin esperar; si no, `red::esperar(consulta.socket(), true, consulta.quiere_escribir(), falta, cancelar)`, con `falta` = lo que queda hasta `limite` en `std::chrono::milliseconds`, nunca negativo. Si devuelve `red::Espera::error` → `sin_relay`. Con el plazo vencido → `sin_relay`.
6. Antes de cada `return`, `cifrado::borrar` sobre los bytes de la huella lenta (con `*lenta` y con el `RelayBuscarCodigo` armado, si quedó en una variable). Lo más simple: una sola salida, o una ayuda `terminar(lenta, resultado)` en un namespace anónimo.

## Bordes
- Nada más que `encontrado` con una huella leída del relay de verdad (huella del relay confirmada por el TLS).
- No registres nada: ni el código, ni la huella lenta, ni la huella del servidor.
- Tope de tiempo siempre: el bucle no puede pasar de `limite`.

Reglas: sin comentarios; nada de memcpy/strcpy/sprintf/new/delete; todo mensaje se lee con `protocolo::leer_mensaje` (el lector de src/common/protocol); solo funciones de Windows que existan en XP.
