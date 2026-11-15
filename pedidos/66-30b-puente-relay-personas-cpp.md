# Pedido 66-30b: `src/server/puente_relay_personas.cpp` (nuevo), las privadas de PuenteRelay

Archivo nuevo `src/server/puente_relay_personas.cpp`, namespace `ventrik::servidor`. Define solo estas cuatro funciones privadas de `PuenteRelay` (declaradas en `server/puente_relay.h`, que va en el contexto con todos sus miembros): `recibir_personas`, `caida`, `olvidar` y `mandar_aviso`. Ninguna otra función de `PuenteRelay` va acá (las demás están o van en otros archivos). Las cuatro viejas en línea de la cabecera no se tocan.

Lo que se usa (ya existe):

- `EleccionDeRelay` (server/puente_partes.h): `empezar(std::vector<protocolo::RelayConocido>, Instante)`, `std::optional<std::pair<std::vector<red::Direccion>, protocolo::RelayConocido>> siguiente(Instante)`, `fallo(Instante)`, `anda()`, `Instante cuando() const`.
- `ConsultaAlRelay` (server/puente_consulta.h): constructor `(const protocolo::RelayConocido&, std::vector<red::Direccion>, const cifrado::ConfigTls&, const cifrado::IdentidadServidor&, Instante)`, `atender(Instante)`, `Fase fase()` con `enum class Fase { conectando, cifrando, esperando_desafio, trabajando, esperando_anotado, anotada, caida }`, `const red::Socket* socket()`, `quiere_escribir()`, `Instante espera(Instante)`, `tomar_personas()` (vector de `protocolo::RelayPersonaNueva { Pase32 pase; red::Direccion ip; }`), `const std::optional<protocolo::RelayAnotado>& anotado()` (con `std::uint16_t tope_personas`), `const std::optional<protocolo::RelayTestigo>& testigo()` (con `std::array<std::uint8_t,32> testigo`), `std::vector<red::Direccion> en_uso()`, `const std::optional<protocolo::MotivoRelay>& negada()`.
- `DatosDelRelay`: `abrir(destinos, pase, ip, ahora)` (bool), `atender(Instante)`, `sockets()`, `tomar()`, `std::vector<protocolo::Pase32> tomar_fallidas()`, `a_medio_abrir()`, `cerrar()`.
- `cifrado::ConfigTls::para_programa()` devuelve `std::unique_ptr<cifrado::ConfigTls>` (common/cifrado/tls.h).
- `protocolo::ControlUdp { TipoDeControlUdp tipo; std::array<std::uint8_t,32> valor{}; }`, `TipoDeControlUdp { testigo, ida_y_vuelta, eco, aviso, prueba }`, `std::vector<std::uint8_t> protocolo::armar_control_udp(const ControlUdp&)` (common/protocol/relay.h).
- `protocolo::EstadoRelay { apagado, conectando, anotado, lleno, sin_respuesta, rechazado }`; `protocolo::ConfigDeRed` con `bool usar_relay` y `std::vector<RelayConocido> relays`.
- `kAvisoDelPuente` (25 s) de puente_partes.h; `cifrado::borrar(gsl::span<std::uint8_t>)` (common/cifrado/secreto.h).

## Comportamiento

1. Includes: `"server/puente_relay.h"`, `<utility>`, `"common/cifrado/secreto.h"`.
2. `recibir_personas(ahora, puede_entrar)`: `const auto& anotado = consulta_->anotado(); auto personas = consulta_->tomar_personas();` y por cada persona, se descarta (sigue con la próxima) si `!anotado`, si `entregadas_.size() >= anotado->tope_personas`, si `entregadas_.count(persona.pase) != 0`, si `!puede_entrar || !puede_entrar(persona.ip)` o si `!datos_.abrir(destinos_, persona.pase, persona.ip, ahora)`. Si pasa: `entregadas_[persona.pase] = Entregada{persona.ip, false};`
3. `caida(ahora)`: primero el estado, mirando `consulta_->negada()`: sin valor → `sin_respuesta`; `MotivoRelay::lleno` → `lleno`; otro motivo → `rechazado`. Después `eleccion_.fallo(ahora); consulta_.reset(); olvidar();`
4. `olvidar()`: `datos_.cerrar(); destinos_.clear(); entregadas_.clear(); numeros_por_relay_.clear();` cada elemento de `enviados_` con `cifrado::borrar` y después `enviados_.clear(); pedir_codigos_ = false; anotada_ = false; ultimo_udp_ = {};`
5. `mandar_aviso(ahora)`: vuelve sin hacer nada si `!anotada_`, si no hay `consulta_`, si `!consulta_->testigo()` o si `!enviar_`; también si `ultimo_udp_ != Instante{}` y (`numeros_por_relay_.empty()` o `ahora - ultimo_udp_ < kAvisoDelPuente`). Si no: arma `protocolo::ControlUdp testigo` con `tipo = TipoDeControlUdp::testigo` y `valor = consulta_->testigo()->testigo`, y `protocolo::ControlUdp aviso` con `tipo = TipoDeControlUdp::aviso` (valor en cero). `auto bytes_testigo = protocolo::armar_control_udp(testigo); const auto bytes_aviso = protocolo::armar_control_udp(aviso);` Por cada destino de `destinos_`: `enviar_(destino, bytes_testigo); enviar_(destino, bytes_aviso);`. Después `cifrado::borrar(testigo.valor); cifrado::borrar(bytes_testigo); ultimo_udp_ = ahora;`

## Qué no hacer

- Nada de comentarios. Nada de `memcpy`/`new`/`delete`. Nunca registres ni muestres pases, testigos, huellas ni direcciones.
- No definas ninguna otra función de `PuenteRelay` ni toques la cabecera.
- Devolvé `src/server/puente_relay_personas.cpp` entero.
