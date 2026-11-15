# Pedido 66-14: `src/client/canal_voz.cpp` con el número de voz

Archivo: `src/client/canal_voz.cpp`. `canal_voz.h` ya declara (no se cambia): `void apretar(Reloj::time_point ahora);`, `void escuchar(Reloj::time_point ahora);`, `void responder_control(const protocolo::ControlUdp& control);`, y los miembros `cifrado::EnviarDatagrama enviar_;` y `std::vector<std::uint8_t> salida_;` (declarados después de `prioridad_` y antes de `sesion_`).

Lo que se usa:
- `common/protocol/relay.h` (ya incluido por el .h): `kSinNumero` (= 0), `std::optional<DatagramaConNumero> separar_numero(gsl::span<const std::uint8_t>)` (da `{numero, resto}`), `bool poner_numero(std::uint64_t numero, gsl::span<const std::uint8_t> resto, std::vector<std::uint8_t>& salida)`, `std::optional<ControlUdp> leer_control_de_voz(gsl::span<const std::uint8_t> resto)`, `std::vector<std::uint8_t> armar_control_de_voz(std::uint64_t numero, const ControlUdp& control)` (vacío si no se pudo), `enum class TipoDeControlUdp { ..., ida_y_vuelta = 2, eco = 3, ... }`, `struct ControlUdp { TipoDeControlUdp tipo; std::array<std::uint8_t, 32> valor; }`.
- `common/red/red.h`: `bool enviar_a(const Socket&, const Direccion& destino, gsl::span<const std::uint8_t>)`, `std::optional<Recibido> recibir_de(const Socket&, gsl::span<std::uint8_t> destino)` (`Recibido{largo, origen}`; sin nada que leer da `nullopt`).
- `tls.h`: el constructor de callback `SesionTls(const ConfigTls& config, const EnviarDatagrama& enviar, const red::Direccion& otro);` y `void entregar(gsl::span<const std::uint8_t> datagrama);` (la sesión ve un solo datagrama entregado, hasta el próximo `apreton`/`leer`; por eso cada datagrama se procesa apenas llega).

## Idea

Cada datagrama de voz que sale lleva delante el número secreto de 8 bytes (`clave_->numero`), y lo que entra se acepta solo con ese número; el número se saca antes de pasarlo al DTLS. Con número 0 no hay voz. Si llega un control `ida_y_vuelta` del servidor (o del relay) con su número, se contesta `eco` con el mismo valor.

## Cambios

1. Constructor: después de `puente_(puente)` se inicializa:
```cpp
      enviar_([this](const red::Direccion& destino, gsl::span<const std::uint8_t> registro) {
        if (clave_ && protocolo::poner_numero(clave_->numero, registro, salida_)) {
          red::enviar_a(socket_, destino, salida_);
        }
      })
```

2. `clave(nueva, secreto)`: al final, si `nueva.numero == protocolo::kSinNumero`: `clave_.reset();` y `puente_.cambiar(puente_.estado, EstadoVoz::sin_conexion);`.

3. `empezar`: la sesión se arma con `std::make_unique<cifrado::SesionTls>(*config_, enviar_, servidor_)` (en vez de `socket_.get()`). Lo demás igual.

4. `apretar(ahora)` nuevo: es exactamente el bloque que hoy está en `atender` dentro de `if (sesion_ && !lista_) { ... }` (el `apreton`, pasar a `lista` o `fallar`).

5. `escuchar(ahora)` nuevo:
```cpp
  std::array<std::uint8_t, protocolo::kMaximoDatagrama + 8> llegado{};
  for (int vuelta = 0; vuelta < kLecturasPorVuelta && sesion_; ++vuelta) {
    const auto recibido = red::recibir_de(socket_, llegado);
    if (!recibido) {
      return;
    }
    const auto separado = protocolo::separar_numero(gsl::span<const std::uint8_t>(llegado).first(recibido->largo));
    if (!separado || separado->numero != clave_->numero || !(recibido->origen == servidor_)) {
      continue;
    }
    if (const auto control = protocolo::leer_control_de_voz(separado->resto)) {
      if (control->tipo == protocolo::TipoDeControlUdp::ida_y_vuelta) {
        responder_control(*control);
      }
      continue;
    }
    sesion_->entregar(separado->resto);
    if (lista_) {
      leer(ahora);
    } else {
      apretar(ahora);
    }
  }
```
(`recibido->largo` nunca pasa de `llegado.size()`; si dudás, recortalo con `std::min`).

6. `responder_control(control)` nuevo: `const auto eco = protocolo::armar_control_de_voz(clave_->numero, protocolo::ControlUdp{protocolo::TipoDeControlUdp::eco, control.valor});` y si no está vacío, `red::enviar_a(socket_, servidor_, eco);`.

7. `atender`: el bloque `if (sesion_ && !lista_) { ... }` pasa a ser:
```cpp
  if (sesion_) {
    escuchar(ahora);
  }
  if (sesion_ && !lista_) {
    apretar(ahora);
  }
```
y se BORRA la línea `leer(ahora);` que hoy está antes del `while (lista_ && puente_.subida.sacar(paquete))` (ahora lee `escuchar`). Lo demás de `atender` igual.

`leer`, `recibir`, `contar`, `fallar`, `enviar`, `hasta_lo_proximo` no cambian.

## Qué no hacer

- Nada de comentarios. Nada de memcpy ni new/delete.
- Nunca registrar el número (es secreto).
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX.
- Devolvé `src/client/canal_voz.cpp` entero.
