# 67-01: cambiar la red del servidor en vivo y UPnP pendiente (src/server/servidor_red.cpp)

Devolvé `src/server/servidor_red.cpp` entero. Solo cambian dos cosas; lo demás queda igual. No toques `servidor.h` (no se agregan miembros ni funciones nuevas a la clase; si hace falta un ayudante, que sea una función libre en el `namespace {}` del principio del archivo).

## 1. `Servidor::cambiar_config_de_red(Conexion& conexion, const protocolo::Marco& marco)`

Hoy lee el mensaje y siempre niega. Tiene que quedar así:

1. `const auto pedido = protocolo::leer_mensaje<protocolo::CambiarConfigDeRed>(marco.cuerpo);` si no hay, `error_de_protocolo(conexion); return;` (igual que hoy).
2. Permiso, con el ayudante que ya existe (declarado en servidor.h, definido en servidor.cpp; ya niega por su cuenta):
   ```
   const auto quien = permiso_para_configurar(conexion, TipoMensaje::cambiar_config_de_red);
   if (!quien) {
     return;
   }
   ```
   `Conexion` es un tipo incompleto en este archivo: no uses ningún campo ni función de `conexion` (ni `.id`, ni `.clave`, ni `.es_dueno()`); solo pasala por referencia a `negar`, `error_de_protocolo` y `permiso_para_configurar`.
3. No hace falta revisar si la config es válida: `leer_mensaje` ya rechaza una inválida y entonces corre el paso 1.
4. Guardar en la base en su hilo, con el mismo molde que `cambiar_config_de_archivos`:
   ```
   const std::uint32_t id = *quien;
   const protocolo::ConfigDeRed config = pedido->config;
   const bool pedido_aceptado = base_.pedir([this, id, config](Base& base) -> std::function<void()> {
     const bool hecho = base.guardar_config_de_red(config);
     return [this, id, config, hecho] { ... };
   });
   if (!pedido_aceptado) {
     negar(conexion, TipoMensaje::cambiar_config_de_red, MotivoNegado::lleno);
   }
   ```
5. Dentro de la función que vuelve al hilo del servidor (`[this, id, config, hecho]`):
   - Si `!hecho`: `avisar(Evento::error_base, red::Direccion{});` y, si `Conexion* conexion = buscar_conectada(id)`, `negar(*conexion, TipoMensaje::cambiar_config_de_red, MotivoNegado::lleno);` y `return`.
   - Guardar la vieja: `const protocolo::ConfigDeRed vieja = config_red_;` y después `config_red_ = config;` (entera: el puerto y la placa nuevos se guardan, pero se usan recién al reiniciar, porque el puerto en uso es `puerto_` y la placa solo se usa al abrir los sockets).
   - Si cambió `aparecer_en_red_local`: `red_local_.abrir(config_red_);` (abre o cierra solo según la config).
   - Si cambió `usar_relay` o cambiaron los relays (ayudante libre `bool mismos_relays(const std::vector<protocolo::RelayConocido>& a, const std::vector<protocolo::RelayConocido>& b)`: mismo tamaño y, en cada posición, mismo `nombre`, mismo `camino.tipo`, mismo `camino.nombre`, `a[i].camino.direccion == b[i].camino.direccion` (escrito así, con `==`; no escribas `red::operator==`) y misma `huella`): volver a iniciar el puente, igual que al arrancar en servidor.cpp:
     ```
     puente_.iniciar(config_red_, identidad_,
                     [this](const red::Direccion& destino, gsl::span<const std::uint8_t> datos) {
                       return red::enviar_a(udp_para(destino), destino, datos);
                     },
                     std::chrono::steady_clock::now());
     ```
     Si no cambiaron, el puente no se toca (las personas que entraron por el relay no se cortan).
   - Si cambió `upnp`: `pedir_upnp();`.
   - Por último: `avisar_config_de_red();` (ayudante que ya existe: les manda la config nueva a todos los dueños conectados).

## 2. UPnP: el pedido queda pendiente si el hilo está ocupado

Hoy, si `upnp_->empezar(...)` devuelve falso porque el hilo de UPnP todavía trabaja en el pedido anterior, el pedido nuevo se pierde. `Instante::min()` en `renovar_upnp_` pasa a ser la marca de pendiente. Sin agregar miembros, las dos funciones quedan exactamente así:

```cpp
void Servidor::pedir_upnp() {
  renovar_upnp_ = Instante::max();
  if (!upnp_) {
    return;
  }
  auto accion = config_red_.upnp ? protocolo::AccionUpnp::poner : protocolo::AccionUpnp::quitar;
  if (!upnp_->empezar(pedido_upnp(accion))) {
    renovar_upnp_ = Instante::min();
  } else if (config_red_.upnp && estado_upnp_ != protocolo::EstadoUpnp::abierto) {
    estado_upnp_ = protocolo::EstadoUpnp::abriendo;
  }
}

void Servidor::atender_upnp(Instante ahora) {
  if (!upnp_) {
    return;
  }
  auto respuesta = upnp_->tomar();
  if (respuesta) {
    const bool estaba_pendiente = renovar_upnp_ == Instante::min();
    guardar_upnp(*respuesta);
    estado_upnp_ = config_red_.upnp ? respuesta->estado : protocolo::EstadoUpnp::apagado;
    ip_del_modem_ = respuesta->ip_externa;
    renovar_upnp_ = estaba_pendiente ? Instante::min() : config_red_.upnp ? ahora + kRenovarUpnp : Instante::max();
  }
  if (ahora >= renovar_upnp_) {
    pedir_upnp();
  }
}
```

El resto (`guardar_upnp`, `estado_upnp_`, `ip_del_modem_`) queda igual. Ninguna variable nueva se llama `pendiente` (ya hay una con ese nombre en el archivo).

## Reglas
- Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete. Nada de registrar direcciones ni relays.
- No cambies firmas existentes ni otras funciones del archivo.
- `Instante`, `Evento`, `Base`, `buscar_conectada`, `permiso_para_configurar`, `avisar_config_de_red`, `base_`, `red_local_`, `puente_`, `identidad_`, `udp_para`, `encolar`, `negar`, `avisar` ya existen y se usan exactamente como en los fragmentos de arriba. En este archivo no existen `Reloj` ni `Estado` (son de servidor.cpp): para la hora usá `std::chrono::steady_clock::now()`.
- Si algo de `<functional>` o `gsl` falta, agregá el include (gsl: `#include <gsl/gsl>`).

## Prueba
`tests/prueba_servidor_red.cpp`: «Cambiar la red: el dueño la cambia en vivo...» y «Marcar UPnP en vivo...». Las demás pruebas de ese archivo tienen que seguir pasando.
