# Pedido 66-27: `src/server/puente_consulta.cpp` (nuevo), parte 1a: ConsultaAlRelay (estado y bucle)

Archivo nuevo `src/server/puente_consulta.cpp`, namespace `ventrik::servidor`. Define de `ConsultaAlRelay` (declarada en `server/puente_consulta.h`, va en el contexto con sus miembros) SOLO: el constructor, `conectar_siguiente`, `caer`, `socket`, `quiere_escribir`, `espera`, `atender` y `tomar_personas`. `avanzar`, `trabajar` y `leer` van en `src/server/puente_consulta_leer.cpp` (otro pedido): acá solo se llaman. `DatosDelRelay` NO va acá (va en `puente_datos.cpp`, otro pedido).

Lo que se usa (ya existe):

- `relay::ConexionDeConsulta` (relay/consulta.h, en el contexto): constructor `(red::Socket, const red::Direccion& origen, const cifrado::ConfigTls&, Instante limite)`, `Avance { sigue, cifrada_recien, cortar } avanzar(Instante, std::vector<protocolo::Marco>&)`, `mandar(m)`, `quiere_escribir()`, `datos_guardados()`, `por_enviar()` (span de lo que falta mandar), `exigir_huella(const cifrado::Huella&)` (bool), `huella_confirmada()`, `socket()`.
- `red::Socket red::empezar_a_conectar(const red::Direccion&)`, `red::Conectando red::revisar_conexion(const red::Socket&)` con `enum class Conectando { esperar, listo, fallo }`; `Socket::valido()`.
- `protocolo::Marco { std::uint16_t tipo; std::vector<std::uint8_t> cuerpo; }`, `std::optional<M> protocolo::leer_mensaje<M>(gsl::span<const std::uint8_t> cuerpo)`.
- `bool protocolo::permitido_en_consultas(TipoMensaje tipo, LadoDeConsulta quien_manda, bool servidor_anotado)`.
- Mensajes: `RelayDesafio{desafio, dificultad}`, `RelayAnotado`, `RelayTestigo`, `RelayPersonaNueva`, `RelayNegado{TipoMensaje pedido; MotivoRelay motivo;}`, `Ping{marca}`, `Pong{marca}` (common/protocol/pedidos.h y relay.h). `protocolo::kDificultadMaxima`.
- De puente_partes.h: `probar_tanda`, `armar_anotar`, `kIntentosPorVuelta`, `kPingDelPuente`, `kPlazoDelPuente`, `kPersonasEnEspera`.
- `cifrado::Huella(const Huella::Bytes&)`; `identidad_.huella().bytes()`.

## Comportamiento

1. Includes: `"server/puente_consulta.h"`, `<algorithm>`, `<utility>`. En un namespace anónimo: `constexpr std::chrono::seconds kPlazoParaAnotarse{30};` y `constexpr std::size_t kMaximoDestinos = 16;`
2. Constructor: guarda todo (`destinos_` movido y recortado a `kMaximoDestinos`), `limite_ = ahora + kPlazoParaAnotarse`, y llama a `conectar_siguiente(ahora)`.
3. `conectar_siguiente(ahora)`: mientras `destino_ < destinos_.size()`: `conectando_ = red::empezar_a_conectar(destinos_[destino_]);` si es válido, `intento_ = ahora` y vuelve; si no, `++destino_`. Si se acabaron, `caer()`.
4. `caer()`: `fase_ = Fase::caida; consulta_.reset(); conectando_ = red::Socket{}; desafio_.reset(); personas_.clear();`
5. `socket()`: `&consulta_->socket()` si hay `consulta_`; `&conectando_` si `conectando_.valido()`; si no, `nullptr`.
6. `quiere_escribir()`: en `conectando`, `conectando_.valido()`; si hay `consulta_`, `consulta_->quiere_escribir() || !consulta_->por_enviar().empty()`; si no, `false`.
7. `espera(ahora)`: `ahora` si la fase es `caida` o `trabajando` o si `consulta_ && consulta_->datos_guardados()`; en `anotada`, `ultimo_envio_ + kPingDelPuente`; en `conectando`, `std::min(limite_, intento_ + kPlazoDelPuente)`; si no, `limite_`.
8. `atender(ahora)`:
   - si `caida`, vuelve. Si la fase no es `anotada` y `ahora >= limite_`, `caer()` y vuelve;
   - en `conectando`: `switch (red::revisar_conexion(conectando_))`: `esperar` → si `ahora >= intento_ + kPlazoDelPuente`, `++destino_; conectar_siguiente(ahora);` y vuelve; `fallo` → `++destino_; conectar_siguiente(ahora);` y vuelve; `listo` → `consulta_ = std::make_unique<relay::ConexionDeConsulta>(std::move(conectando_), destinos_[destino_], config_, limite_);` si `!consulta_->exigir_huella(cifrado::Huella(relay_.huella))`, `caer()` y vuelve; `fase_ = Fase::cifrando; ultimo_envio_ = ahora;` y sigue abajo;
   - en `anotada`, si `ahora - ultimo_envio_ >= kPingDelPuente`: `consulta_->mandar(protocolo::Ping{}); ultimo_envio_ = ahora;`
   - `trabajar(ahora);`
   - hasta 4 vueltas: `avanzar(ahora);` y corta si la fase es `caida` o si `consulta_->por_enviar().empty() && !consulta_->datos_guardados()`.
9. `tomar_personas()`: `return std::exchange(personas_, {});`

## Qué no hacer

- Nada de comentarios. Nada de `memcpy`/`new`/`delete`. Nunca registres ni muestres pases, testigos, desafíos ni huellas.
- No escribas `DatosDelRelay`, `avanzar`, `trabajar` ni `leer` acá. No cambies la cabecera.
- Devolvé `src/server/puente_consulta.cpp` entero.
