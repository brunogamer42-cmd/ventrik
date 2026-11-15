# Pedido 66-31: `src/server/puente_relay_avisos.cpp` (nuevo), parte 2 de PuenteRelay

Archivo nuevo `src/server/puente_relay_avisos.cpp`, namespace `ventrik::servidor`. Define estas públicas de `PuenteRelay` (declaradas en `server/puente_relay.h`, en el contexto con todos sus miembros): `atender_control`, `admitida`, `cortar`, `salio`, `alta_de_voz`, `baja_de_voz`, `codigos`, `pide_codigos`, `anotado_en`. Las demás ya están en `puente_relay.cpp` y `puente_relay_personas.cpp`: no las repitas. No toques la cabecera.

Lo que se usa (ya existe):

- Miembros: `consulta_` (`std::unique_ptr<ConsultaAlRelay>`), `destinos_` (`std::vector<red::Direccion>`), `entregadas_` (`std::map<protocolo::Pase32, Entregada>` con `Entregada { red::Direccion ip; bool admitida; }`), `numeros_por_relay_` (`std::set<std::uint64_t>`), `enviados_` (`std::vector<std::array<std::uint8_t, 32>>`), `pedir_codigos_`, `anotada_`, `ultimo_udp_`, `enviar_` (`std::function<bool(const red::Direccion&, gsl::span<const std::uint8_t>)>`).
- `template <typename M> void ConsultaAlRelay::mandar(const M&)` (solo manda si la consulta está anotada) y `const protocolo::RelayConocido& ConsultaAlRelay::relay()` con `cifrado::Huella::Bytes huella`.
- Mensajes (common/protocol/relay.h): `RelayAdmitida { Pase32 pase; }`, `RelayCortar { red::Direccion ip; std::uint32_t segundos; }`, `RelayAltaDeVoz { Pase32 pase; std::uint64_t numero; }`, `RelayBajaDeVoz { std::uint64_t numero; }`, `RelayAnotarCodigo { std::array<std::uint8_t,32> huella_lenta; std::uint64_t vence_ms; }`, `RelayQuitarCodigo { std::array<std::uint8_t,32> huella_lenta; }`.
- `protocolo::ControlUdp { TipoDeControlUdp tipo; std::array<std::uint8_t,32> valor{}; }`, `protocolo::armar_control_udp(const ControlUdp&)` → `std::vector<std::uint8_t>`.
- `HuellaLentaGuardada { std::array<std::uint8_t,32> huella_lenta; std::uint64_t vence_ms; }` (server/base.h).
- `red::Direccion red::normalizada(const red::Direccion&)` y `operator==` de `red::Direccion` (common/red/red.h).
- `kCodigosPorRelay` (100) de puente_partes.h; `cifrado::borrar(gsl::span<std::uint8_t>)` (common/cifrado/secreto.h).

## Comportamiento

1. Includes: `"server/puente_relay.h"`, `<algorithm>`, `<utility>`, `"common/cifrado/secreto.h"`. En un namespace anónimo: `constexpr std::size_t kNumerosPorRelay = 1024;`
2. Todas las de abajo, salvo `salio`, `pide_codigos` y `anotado_en`, vuelven sin hacer nada si `!anotada_ || !consulta_`.
3. `atender_control(control, origen, ahora)`: además, vuelve si `!enviar_`, si `control.tipo != TipoDeControlUdp::ida_y_vuelta` o si ningún destino de `destinos_` cumple `red::normalizada(destino) == red::normalizada(origen)`. Si pasa: `protocolo::ControlUdp eco; eco.tipo = TipoDeControlUdp::eco; eco.valor = control.valor; enviar_(origen, protocolo::armar_control_udp(eco));` (`ahora` no se usa: dejalo sin nombre).
4. `admitida(pase)`: si `pase` no está en `entregadas_`, vuelve. Si está: `admitida = true`, y manda `protocolo::RelayAdmitida` con ese pase.
5. `cortar(ip, segundos)`: solo si alguna `Entregada` tiene `ip == ip` (con `red::normalizada` en los dos lados): manda `protocolo::RelayCortar` con `ip` y `segundos`.
6. `salio(pase)`: `entregadas_.erase(pase);` y nada más.
7. `alta_de_voz(pase, numero)`: vuelve si `numero == 0` o si `pase` no está en `entregadas_`. Si `numeros_por_relay_.empty()`, `ultimo_udp_ = {};` (así el próximo `atender` manda el testigo y el aviso por UDP enseguida). Si `numeros_por_relay_.size() < kNumerosPorRelay`, `numeros_por_relay_.insert(numero);`. Manda `protocolo::RelayAltaDeVoz` con `pase` y `numero`.
8. `baja_de_voz(numero)`: si `numeros_por_relay_.erase(numero) == 0`, vuelve. Si no, manda `protocolo::RelayBajaDeVoz` con `numero`.
9. `codigos(activos)`:
   - primero lo que falta: cada elemento de `enviados_` que no está como `huella_lenta` de ningún `activos` → manda `protocolo::RelayQuitarCodigo` con esa huella, le pasa `cifrado::borrar` y sale de `enviados_` (con `erase`/`remove_if`, sin saltear ninguno);
   - después lo nuevo, en el orden de `activos`: cada uno cuya `huella_lenta` no está en `enviados_`, mientras `enviados_.size() < kCodigosPorRelay` → manda `protocolo::RelayAnotarCodigo` con `huella_lenta` y `vence_ms`, y `enviados_.push_back(huella_lenta)`.
   - Cada mensaje armado en el stack con una huella lenta pasa por `cifrado::borrar(mensaje.huella_lenta)` después de mandarlo.
10. `pide_codigos()`: `return std::exchange(pedir_codigos_, false);`
11. `anotado_en()`: `std::nullopt` si `!anotada_ || !consulta_`; si no, `consulta_->relay().huella`.

## Qué no hacer

- Nada de comentarios. Nada de `memcpy`/`new`/`delete`. Nunca registres ni muestres pases, números de voz, huellas lentas ni direcciones.
- No definas las funciones que ya están en `puente_relay.cpp` (`iniciar`, `para_leer`, `para_escribir`, `espera`, `atender`, `tomar_nuevas`, `atender_consulta`) ni en `puente_relay_personas.cpp` (`olvidar`, `recibir_personas`, `caida`, `mandar_aviso`).
- Devolvé `src/server/puente_relay_avisos.cpp` entero.
