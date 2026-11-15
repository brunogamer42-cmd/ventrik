# Pedido 66-27b: `src/server/puente_consulta_leer.cpp` (nuevo): ConsultaAlRelay lee y trabaja

Archivo nuevo `src/server/puente_consulta_leer.cpp`, namespace `ventrik::servidor`. Define de `ConsultaAlRelay` (declarada en `server/puente_consulta.h`, va en el contexto con sus miembros) SOLO las tres privadas `avanzar`, `trabajar` y `leer`. Lo demás (constructor, `caer`, `atender`, etc.) ya está en `src/server/puente_consulta.cpp`: `caer()` se llama, no se define. `DatosDelRelay` NO va acá (va en `puente_datos.cpp`, otro pedido).

Lo que se usa (ya existe):

- `relay::ConexionDeConsulta` (relay/consulta.h, en el contexto): constructor `(red::Socket, const red::Direccion& origen, const cifrado::ConfigTls&, Instante limite)`, `Avance { sigue, cifrada_recien, cortar } avanzar(Instante, std::vector<protocolo::Marco>&)`, `mandar(m)`, `quiere_escribir()`, `datos_guardados()`, `por_enviar()` (span de lo que falta mandar), `exigir_huella(const cifrado::Huella&)` (bool), `huella_confirmada()`, `socket()`.
- `red::Socket red::empezar_a_conectar(const red::Direccion&)`, `red::Conectando red::revisar_conexion(const red::Socket&)` con `enum class Conectando { esperar, listo, fallo }`; `Socket::valido()`.
- `protocolo::Marco { std::uint16_t tipo; std::vector<std::uint8_t> cuerpo; }`, `std::optional<M> protocolo::leer_mensaje<M>(gsl::span<const std::uint8_t> cuerpo)`.
- `bool protocolo::permitido_en_consultas(TipoMensaje tipo, LadoDeConsulta quien_manda, bool servidor_anotado)`.
- Mensajes: `RelayDesafio{desafio, dificultad}`, `RelayAnotado`, `RelayTestigo`, `RelayPersonaNueva`, `RelayNegado{TipoMensaje pedido; MotivoRelay motivo;}`, `Ping{marca}`, `Pong{marca}` (common/protocol/pedidos.h y relay.h). `protocolo::kDificultadMaxima`.
- De puente_partes.h: `probar_tanda`, `armar_anotar`, `kIntentosPorVuelta`, `kPingDelPuente`, `kPlazoDelPuente`, `kPersonasEnEspera`.
- `cifrado::Huella(const Huella::Bytes&)`; `identidad_.huella().bytes()`.

## Comportamiento

1. Includes: `"server/puente_consulta.h"`, `<vector>`. Sin namespace anónimo.
2. `avanzar(ahora)`: `std::vector<protocolo::Marco> marcos; const auto avance = consulta_->avanzar(ahora, marcos);` si `avance == cifrada_recien`: si `!consulta_->huella_confirmada()`, `caer()` y vuelve; si no, `fase_ = Fase::esperando_desafio`. Después cada marco en orden con `leer(marco, ahora)`, y si la fase quedó `caida`, vuelve. Al final, si `avance == cortar`, `caer()`.
3. `trabajar(ahora)`: solo en `trabajando` con `desafio_`. `auto prueba = probar_tanda(*desafio_, identidad_.huella().bytes(), siguiente_, kIntentosPorVuelta);` sin valor, vuelve. Con valor: `auto anotar = armar_anotar(identidad_, relay_.huella, *desafio_, *prueba);` sin valor → `caer()`; si no, `consulta_->mandar(*anotar); ultimo_envio_ = ahora; fase_ = Fase::esperando_anotado;`
4. `leer(marco, ahora)`: `const auto tipo = static_cast<protocolo::TipoMensaje>(marco.tipo);` si la fase es `cifrando` o `!protocolo::permitido_en_consultas(tipo, protocolo::LadoDeConsulta::relay, fase_ == Fase::anotada)`, `caer()` y vuelve. Según `tipo` (si `leer_mensaje` falla en cualquiera de estos, `caer()`):
    - `relay_desafio`: solo en `esperando_desafio` y con `dificultad <= kDificultadMaxima`; si no, `caer()`. `desafio_ = *m; siguiente_ = 0; fase_ = Fase::trabajando;`
    - `relay_anotado`: solo en `esperando_anotado` (si no, `caer()`): `anotado_ = *m; desafio_.reset(); fase_ = Fase::anotada; ultimo_envio_ = ahora;`
    - `relay_testigo`: `testigo_ = *m;`
    - `relay_persona_nueva`: `if (personas_.size() < kPersonasEnEspera) personas_.push_back(*m);`
    - `relay_negado`: si `m->pedido == relay_anotar && m->motivo == MotivoRelay::prueba_de_trabajo && fase_ == esperando_anotado`, `fase_ = Fase::esperando_desafio` (el relay manda otro desafío); si no, si `fase_ == anotada && m->pedido != relay_anotar`, no hace nada; si no, `negada_ = m->motivo;` y `caer()`;
    - `ping`: `protocolo::Pong pong; pong.marca = m->marca; consulta_->mandar(pong); ultimo_envio_ = ahora;`
    - cualquier otro tipo permitido: no hace nada.

## Qué no hacer

- Nada de comentarios. Nada de `memcpy`/`new`/`delete`. Nunca registres ni muestres pases, testigos, desafíos ni huellas.
- No escribas `DatosDelRelay` ni ninguna otra función de `ConsultaAlRelay` acá. No cambies la cabecera.
- Devolvé `src/server/puente_consulta_leer.cpp` entero.
