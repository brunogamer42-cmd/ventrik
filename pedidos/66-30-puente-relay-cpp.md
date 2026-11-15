# Pedido 66-30: `src/server/puente_relay.cpp` (nuevo), parte 1 de PuenteRelay

Archivo nuevo `src/server/puente_relay.cpp`, namespace `ventrik::servidor`. Define estas funciones de `PuenteRelay` (declaradas en `server/puente_relay.h`, que va en el contexto con todos sus miembros): `iniciar`, `para_leer`, `para_escribir`, `espera`, `atender`, `tomar_nuevas` y la privada `atender_consulta`. Las privadas `olvidar`, `recibir_personas`, `caida` y `mandar_aviso` YA están definidas en `src/server/puente_relay_personas.cpp`: se llaman, no se escriben. Las otras públicas (`atender_control`, `admitida`, `cortar`, `salio`, `alta_de_voz`, `baja_de_voz`, `codigos`, `pide_codigos`, `anotado_en`) tampoco van acá. Las cuatro viejas en línea de la cabecera no se tocan.

Lo que se usa (ya existe):

- `EleccionDeRelay` (server/puente_partes.h): `empezar(std::vector<protocolo::RelayConocido>, Instante)`, `std::optional<std::pair<std::vector<red::Direccion>, protocolo::RelayConocido>> siguiente(Instante)`, `fallo(Instante)`, `anda()`, `Instante cuando() const`.
- `ConsultaAlRelay` (server/puente_consulta.h): constructor `(const protocolo::RelayConocido&, std::vector<red::Direccion>, const cifrado::ConfigTls&, const cifrado::IdentidadServidor&, Instante)`, `atender(Instante)`, `Fase fase()` con `enum class Fase { conectando, cifrando, esperando_desafio, trabajando, esperando_anotado, anotada, caida }`, `const red::Socket* socket()`, `quiere_escribir()`, `Instante espera(Instante)`, `tomar_personas()` (vector de `protocolo::RelayPersonaNueva { Pase32 pase; red::Direccion ip; }`), `const std::optional<protocolo::RelayAnotado>& anotado()` (con `std::uint16_t tope_personas`), `const std::optional<protocolo::RelayTestigo>& testigo()` (con `std::array<std::uint8_t,32> testigo`), `std::vector<red::Direccion> en_uso()`, `const std::optional<protocolo::MotivoRelay>& negada()`.
- `DatosDelRelay`: `abrir(destinos, pase, ip, ahora)` (bool), `atender(Instante)`, `sockets()`, `tomar()`, `std::vector<protocolo::Pase32> tomar_fallidas()`, `a_medio_abrir()`, `cerrar()`.
- `cifrado::ConfigTls::para_programa()` devuelve `std::unique_ptr<cifrado::ConfigTls>` (common/cifrado/tls.h).
- `protocolo::ControlUdp { TipoDeControlUdp tipo; std::array<std::uint8_t,32> valor{}; }`, `TipoDeControlUdp { testigo, ida_y_vuelta, eco, aviso, prueba }`, `std::vector<std::uint8_t> protocolo::armar_control_udp(const ControlUdp&)` (common/protocol/relay.h).
- `protocolo::EstadoRelay { apagado, conectando, anotado, lleno, sin_respuesta, rechazado }`; `protocolo::ConfigDeRed` con `bool usar_relay` y `std::vector<RelayConocido> relays`.
- `kAvisoDelPuente` (25 s) de puente_partes.h; `cifrado::borrar(gsl::span<std::uint8_t>)` (common/cifrado/secreto.h).

## Comportamiento

1. Includes: `"server/puente_relay.h"`, `<algorithm>`, `<utility>`, `"common/cifrado/secreto.h"`.
2. `iniciar(config, identidad, enviar, ahora)`: `cerrar(); ultimo_udp_ = {};` Si `!config.usar_relay || config.relays.empty()`, devuelve `false`. Si no: `identidad_ = &identidad; enviar_ = std::move(enviar);` si `!config_`, `config_ = cifrado::ConfigTls::para_programa();` y si sigue nulo, `false`. Después `eleccion_.empezar(config.relays, ahora); prendido_ = true; estado_ = protocolo::EstadoRelay::conectando;` y `true`.
3. `para_leer()`: un vector con `consulta_->socket()` solo si hay `consulta_`, su fase no es `conectando` y el puntero no es nulo; si no, vacío.
4. `para_escribir()`: `datos_.sockets()`, y además `consulta_->socket()` si hay `consulta_`, `consulta_->quiere_escribir()` y el puntero no es nulo.
5. `espera(ahora)`:
   - si `!prendido_`, `ahora + std::chrono::hours(1)`;
   - si no hay `consulta_`, `std::max(eleccion_.cuando(), ahora + std::chrono::milliseconds(50))`;
   - si no, `auto cuando = consulta_->espera(ahora);` si la fase es `conectando` o `datos_.a_medio_abrir() > 0`, `cuando = std::min(cuando, ahora + std::chrono::milliseconds(250));` si `anotada_ && consulta_->testigo()`: con `ultimo_udp_ == Instante{}`, `cuando = ahora`; si no, con `!numeros_por_relay_.empty()`, `cuando = std::min(cuando, ultimo_udp_ + kAvisoDelPuente)`. Devuelve `cuando`.
6. `atender(ahora, puede_entrar)`: si `!prendido_`, vuelve. `atender_consulta(ahora, puede_entrar); datos_.atender(ahora);` luego `auto fallidas = datos_.tomar_fallidas();` y por cada una: `entregadas_.erase(pase); cifrado::borrar(pase);`. Al final `mandar_aviso(ahora);`.
7. `atender_consulta(ahora, puede_entrar)`:
   - sin `consulta_`: `auto elegido = eleccion_.siguiente(ahora);` sin valor, vuelve; con valor, `consulta_ = std::make_unique<ConsultaAlRelay>(elegido->second, std::move(elegido->first), *config_, *identidad_, ahora); estado_ = protocolo::EstadoRelay::conectando;`
   - `consulta_->atender(ahora);` si la fase es `caida`, `caida(ahora);` y vuelve. Si no es `anotada`, vuelve.
   - la primera vez que la ve `anotada` (`!anotada_`): `anotada_ = true; estado_ = protocolo::EstadoRelay::anotado; eleccion_.anda(); destinos_ = consulta_->en_uso(); pedir_codigos_ = true; ultimo_udp_ = {};`
   - `recibir_personas(ahora, puede_entrar);`
8. `tomar_nuevas()`: `return datos_.tomar();`

## Qué no hacer

- Nada de comentarios. Nada de `memcpy`/`new`/`delete`. Nunca registres ni muestres pases, testigos, huellas ni direcciones.
- No definas `olvidar`, `recibir_personas`, `caida`, `mandar_aviso` ni las otras públicas (van en otro archivo) ni toques la cabecera.
- Devolvé `src/server/puente_relay.cpp` entero.
