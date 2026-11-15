# Pedido 66-36: `src/server/servidor.cpp`, parte 2 (el servidor le avisa al relay)

Archivo grande que ya existe: cambiá solo lo de abajo, con bloques BUSCAR/REEMPLAZAR. No toques nada más.

Lo que ya existe y se usa:

- `PuenteRelay puente_` (server/puente_relay.h): `void salio(const protocolo::Pase32&)`, `void admitida(const protocolo::Pase32&)`, `void cortar(const red::Direccion& ip, std::uint32_t segundos)`, `void alta_de_voz(const protocolo::Pase32& pase, std::uint64_t numero)`.
- Privadas de `Servidor` (server/servidor.h): `void sin_voz(std::uint32_t id);` (da de baja la voz y avisa al relay) y `void pedir_codigos();`.
- `Conexion::por_relay` (`std::optional<protocolo::Pase32>`), ya en `struct Servidor::Conexion`.
- `opciones_.proteccion.tiempo_de_bloqueo` (`std::chrono::seconds`).
- `protocolo::ClaveVoz` tiene `std::uint64_t numero`.
- `void sumar_huella_lenta(InvitacionNueva& nueva, const protocolo::CodigoCorto& codigo, const protocolo::ConfigDeRed& red)` (server/invitaciones.h, ya incluido). `InvitacionNueva::huella_lenta` es `std::optional<std::array<std::uint8_t, 32>>`.
- `std::vector<red::Direccion> protocolo::direcciones_para_invitar(const std::vector<red::Placa>& placas, std::uint16_t puerto)` (common/protocol/caminos.h), `std::vector<red::Placa> red::placas()`, `red::normalizada(const red::Direccion&)`, `protocolo::kMaximoCaminosDirectos` (4).

## Cambios

1. Los cuatro `voz_->baja(...)` del archivo pasan a `sin_voz(...)` con el mismo argumento: en `quitar_terminadas` (`voz_->baja(id);`), en `entrar_a_canal` (`voz_->baja(conexion.id);`, la rama de `pedido->canal == 0`), en la parte de `restringida(conexion) && conexion.canal != 0` (`voz_->baja(conexion.id);`) y en `desplazar` (`voz_->baja(id);`).

2. En `quitar_terminadas`, en el primer `for` (el que recorre `conexiones_`), al principio del cuerpo:
   ```cpp
       if (conexion->terminar && conexion->por_relay) {
         puente_.salio(*conexion->por_relay);
       }
   ```

3. En `entrar_a_canal`, justo después de `encolar(conexion, *clave);`:
   ```cpp
       if (conexion.por_relay) {
         puente_.alta_de_voz(*conexion.por_relay, clave->numero);
       }
   ```

4. En la admisión de la presentación, justo después de la única línea `  conexion.estado = Estado::conectada;` (la que sigue a `conexion.sin_segundo_paso = ...`):
   ```cpp
     if (conexion.por_relay) {
       puente_.admitida(*conexion.por_relay);
     }
   ```

5. `Servidor::falla`: dentro del `if (proteccion_.fallo(origen, Reloj::now())) {`, al final, `puente_.cortar(origen, static_cast<std::uint32_t>(opciones_.proteccion.tiempo_de_bloqueo.count()));`.

6. `Servidor::atender_invitaciones`:
   - El bloque `if (!config_red_.ocultar_ip && ip_del_modem_) { ... }` pasa a `if (!config_red_.ocultar_ip) { ... }` con adentro: primero lo de hoy, envuelto en `if (ip_del_modem_) { ... }`; después
     ```cpp
           for (const auto& direccion : protocolo::direcciones_para_invitar(red::placas(), puerto_)) {
             const auto& directos = creada->caminos.directos;
             const bool repetida = std::any_of(directos.begin(), directos.end(), [&direccion](const protocolo::Camino& camino) {
               return red::normalizada(camino.direccion) == red::normalizada(direccion);
             });
             if (!repetida && directos.size() < protocolo::kMaximoCaminosDirectos) {
               creada->caminos.directos.push_back(
                   {direccion.familia == red::Familia::ipv6 ? protocolo::TipoDeCamino::ipv6 : protocolo::TipoDeCamino::ipv4,
                    direccion, {}});
             }
           }
     ```
   - En la captura de `base_.pedir([this, ...](Base& base)`, sumá `config = config_red_` (no la llames `red`: taparía el namespace `red`). Dentro, en vez de `const auto creado = nueva ? base.crear_invitacion(*nueva, ahora) : std::nullopt;` va:
     ```cpp
             auto lista = nueva;
             if (lista) {
               sumar_huella_lenta(*lista, creada->codigo, config);
             }
             const auto creado = lista ? base.crear_invitacion(*lista, ahora) : std::nullopt;
             if (lista && lista->huella_lenta) {
               cifrado::borrar(*lista->huella_lenta);
             }
     ```
   - En la función que devuelve (`return [this, id, tipo, nueva, quitar, creada, creado, anulada, guardadas = ...] {`), lo primero del cuerpo, antes de `Conexion* pidio = buscar_conectada(id);`: `if (creado || anulada) { pedir_codigos(); }`.

7. `Servidor::usar_invitacion`: en la función que devuelve el trabajo de la base (`return [this, marca, es_codigo, quien, ip, falta, resultado] {`), lo primero del cuerpo: `if (resultado.uso == UsoDeInvitacion::usada) { pedir_codigos(); }`.

## Qué no hacer

- Nada de comentarios. Nada de `memcpy`/`new`/`delete`. Nunca registres ni muestres pases, números de voz, códigos, huellas lentas ni direcciones.
- No cambies `aceptar_nuevas`, `puede_conectarse`, `sumar_conexion`, `correr` ni la `alta` de voz (ya están).
- Clásica (VS2017, /W4 /WX): sin conversiones que pierdan datos, sin capturas sin usar.
