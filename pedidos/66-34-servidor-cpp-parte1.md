# Pedido 66-34: `src/server/servidor.cpp`, parte 1 (el puente del relay entra al bucle)

Archivo grande que ya existe: cambiá solo lo de abajo, con bloques BUSCAR/REEMPLAZAR. No toques nada más.

Lo que ya existe y se usa:

- `PuenteRelay puente_` (server/puente_relay.h, en el contexto): `bool iniciar(const protocolo::ConfigDeRed& config, const cifrado::IdentidadServidor& identidad, EnviarUdp enviar, Instante ahora)` con `using EnviarUdp = std::function<bool(const red::Direccion&, gsl::span<const std::uint8_t>)>`; `std::vector<const red::Socket*> para_leer() const`; `std::vector<const red::Socket*> para_escribir() const`; `Instante espera(Instante ahora) const`. `kSocketsDelPuente` (5) llega por esa cabecera.
- `cifrado::IdentidadServidor& identidad_`, `const red::Socket& udp_para(const red::Direccion&) const`, `bool red::enviar_a(const red::Socket&, const red::Direccion&, gsl::span<const std::uint8_t>)`.
- `Voz::alta(std::uint32_t id, std::uint32_t canal, Instante ahora, const Derivar& derivar)` (la nueva, sin IP).
- Declarados en `server/servidor.h` (en el contexto): `bool puede_conectarse(const red::Direccion& ip);` y `bool sumar_conexion(red::Socket socket, const red::Direccion& origen, std::optional<protocolo::Pase32> por_relay);` (privadas de `Servidor`; las definís acá).

## Cambios

1. En `struct Servidor::Conexion`, justo después de `  std::optional<protocolo::Pase32> pase;`, sumá `  std::optional<protocolo::Pase32> por_relay;`.

2. En el constructor de `Servidor`, la línea `std::min(opciones_.conexiones_maximas, static_cast<std::size_t>(FD_SETSIZE - 3));` pasa a `std::min(opciones_.conexiones_maximas, static_cast<std::size_t>(FD_SETSIZE - 6 - kSocketsDelPuente));`. Arriba de esa asignación (dentro del cuerpo del constructor) va `static_assert(FD_SETSIZE > 6 + kSocketsDelPuente, "");`.

3. La línea `  puente_.iniciar(config_red_);` pasa a:
   ```cpp
   puente_.iniciar(config_red_, identidad_,
                   [this](const red::Direccion& destino, gsl::span<const std::uint8_t> datos) {
                     return red::enviar_a(udp_para(destino), destino, datos);
                   },
                   Reloj::now());
   ```

4. En `Servidor::correr`:
   - se saca el bloque
     ```cpp
         for (const red::Socket* socket : puente_.sockets()) {
           FD_SET(static_cast<SOCKET>(socket->get()), &lectura);
         }
     ```
   - y justo después del bloque `if (ahora >= aceptar_desde_) { ... } else { ... }` (antes de `for (const auto& conexion : conexiones_) {`) va:
     ```cpp
         for (const red::Socket* socket : puente_.para_leer()) {
           FD_SET(static_cast<SOCKET>(socket->get()), &lectura);
         }
         for (const red::Socket* socket : puente_.para_escribir()) {
           FD_SET(static_cast<SOCKET>(socket->get()), &escritura);
         }
         espera = std::min(espera, std::max(std::chrono::milliseconds{0},
                                            std::chrono::ceil<std::chrono::milliseconds>(puente_.espera(ahora) - ahora)));
     ```

5. `Servidor::aceptar_nuevas` se parte en dos funciones nuevas, sin cambiar lo que hace:
   - `bool Servidor::puede_conectarse(const red::Direccion& origen)`: lo que hoy va desde `const auto veredicto = proteccion_.nueva_conexion(origen, Reloj::now());` hasta el chequeo de pendientes inclusive (veredicto con su `avisar`, `conexiones_maximas` con `Evento::lleno`, `conexiones_por_ip` con `Evento::demasiadas_por_ip`, pendientes con `Evento::demasiadas_pendientes`), con cada `continue;` cambiado por `return false;`, y `return true;` al final. El parámetro se llama `origen`.
   - `bool Servidor::sumar_conexion(red::Socket socket, const red::Direccion& origen, std::optional<protocolo::Pase32> por_relay)`: `auto conexion = std::make_unique<Conexion>(); conexion->socket = std::move(socket); conexion->origen = origen; conexion->por_relay = por_relay;` después el `tls` y el `limite` exactamente como hoy; si `conexion->tls->ok()`, el `push_back` y `return true;`; si no, `return false;`.
   - `aceptar_nuevas` queda con el `for`, el `red::aceptar` y su `if (!aceptada)` como hoy, y después solo:
     ```cpp
         const red::Direccion origen = aceptada->second;
         if (puede_conectarse(origen)) {
           sumar_conexion(std::move(aceptada->first), origen, std::nullopt);
         }
     ```
   - Las dos nuevas se definen justo antes de `void Servidor::aceptar_nuevas`.

6. En `Servidor::entrar_a_canal`, `voz_->alta(conexion.id, ip_de_tope(conexion.origen), pedido->canal, Reloj::now(),` pasa a `voz_->alta(conexion.id, pedido->canal, Reloj::now(),` (el resto de esa llamada igual). Si con eso `ip_de_tope` queda sin ningún uso en el archivo, no lo borres igual (lo usa `puede_conectarse`).

## Qué no hacer

- Nada de comentarios. Nada de `memcpy`/`new`/`delete`. Nunca registres pases ni direcciones nuevas.
- No cambies los otros `voz_->baja`, `falla`, `quitar_terminadas` ni `atender_invitaciones` (van en otro pedido).
- Clásica (VS2017, /W4 /WX): sin conversiones que pierdan datos.
- El `puede_entrar(canales_, ...)` libre (de server/permisos.h) que ya se usa en este archivo es otra cosa y queda igual; la nueva se llama `puede_conectarse` justamente para no taparlo.
