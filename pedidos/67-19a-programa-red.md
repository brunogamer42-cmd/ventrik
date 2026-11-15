# 67-19a: programa.cpp lleva la red al asistente, a la configuración y a la creación (src/client/ui/programa.cpp)

Archivo: `src/client/ui/programa.cpp`. El archivo es grande: devolvé solo los bloques de cambios. Cambiá **solo** lo que dice acá; ninguna otra línea cambia.

Estas líneas están en el archivo tal cual, cada una una sola vez:

```cpp
  void abrir_asistente() {
    pantalla.limitado = servidor_limitado();
    pantalla.limitado = aca && servidor_limitado();
      hostear_.paso = Paso::invitar;
    ordenar({protocolo::PedirConfigSeguridad{}, protocolo::PedirRegistro{}, protocolo::PedirConfigDeArchivos{},
             protocolo::PedirInvitaciones{}});
    nuevo.red.solo_con_invitacion = creacion.solo_con_invitacion;
    if (pedido.archivos && en_vivo) {
      ordenar({protocolo::CambiarConfigDeArchivos{*pedido.archivos}});
      hostear_.cargando_archivos = false;
  bool confirmar_quitar_ = false;
```

Contexto: `PantallaHostear` tiene `RedDelPaso red` (campos `config` de tipo `protocolo::ConfigDeRed`, `sin_upnp`, y otros) y la función libre `poner_red(RedDelPaso&, const protocolo::ConfigDeRed&)` (las dos en `src/client/ui/hostear.h`, ya incluido). `Creacion` tiene `protocolo::ConfigDeRed red`. `guardados_.relays` es `std::vector<protocolo::RelayConocido>`. La sesión ya acepta las órdenes `protocolo::PedirConfigDeRed{}` y `protocolo::CambiarConfigDeRed{config}`, y la novedad `protocolo::ConfigDeRedDelServidor{config, estado}`.

## Cambios

1. Un método nuevo, justo antes de `void abrir_asistente() {`:
```cpp
  void red_inicial(PantallaHostear& pantalla, protocolo::ConfigDeRed config) {
    pantalla.red.sin_upnp = !desde_windows(6, 2);
    if (config.relays.empty()) {
      config.relays = guardados_.relays;
    }
    poner_red(pantalla.red, config);
  }
```

2. En `abrir_asistente()`, después de `pantalla.limitado = servidor_limitado();`:
```cpp
    protocolo::ConfigDeRed inicial;
    inicial.upnp = desde_windows(6, 2);
    inicial.usar_relay = !inicial.upnp && !guardados_.relays.empty();
    red_inicial(pantalla, std::move(inicial));
```

3. En `abrir_configuracion()`:
   - después de `pantalla.limitado = aca && servidor_limitado();`: `red_inicial(pantalla, {});`
   - dentro del `if (recien_creado) {`, se borra la línea `      hostear_.paso = Paso::invitar;` (las otras dos quedan).
   - la lista de `ordenar({...})` del final suma `protocolo::PedirConfigDeRed{}` al final:
```cpp
    ordenar({protocolo::PedirConfigSeguridad{}, protocolo::PedirRegistro{}, protocolo::PedirConfigDeArchivos{},
             protocolo::PedirInvitaciones{}, protocolo::PedirConfigDeRed{}});
```

4. En `crear_mi_servidor`, la línea `nuevo.red.solo_con_invitacion = creacion.solo_con_invitacion;` pasa a dos:
```cpp
    nuevo.red = std::move(creacion.red);
    nuevo.red.solo_con_invitacion = creacion.solo_con_invitacion;
```

5. En `atender_hostear`, justo después del bloque de tres líneas `    if (pedido.archivos && en_vivo) {` … `      ordenar({protocolo::CambiarConfigDeArchivos{*pedido.archivos}});` … `    }`:
```cpp
    if (pedido.red && en_vivo) {
      hostear_.error.clear();
      ordenar({protocolo::CambiarConfigDeRed{*pedido.red}});
    }
```

6. En la cadena de `else if` donde se atiende `protocolo::ConfigDeArchivosDelServidor`: termina con `      hostear_.cargando_archivos = false;` y, en la línea siguiente, `    }` (que cierra la cadena). Entre esas dos líneas van dos ramas más (la `    }` final queda, y cierra la última rama nueva):
```cpp
    } else if (negado != nullptr && (negado->pedido == protocolo::TipoMensaje::pedir_config_de_red ||
                                     negado->pedido == protocolo::TipoMensaje::cambiar_config_de_red)) {
      hostear_.error = cliente::explicar(pantalla_.idioma, negado->motivo);
      if (negado->pedido == protocolo::TipoMensaje::cambiar_config_de_red) {
        ordenar({protocolo::PedirConfigDeRed{}});
      }
    } else if (const auto* de_red = std::get_if<protocolo::ConfigDeRedDelServidor>(&novedad);
               de_red != nullptr && en_hostear_ && hostear_.configurando) {
      red_inicial(hostear_, de_red->config);
      upnp_del_servidor_ = de_red->estado.upnp;
```

7. Miembro nuevo, después de `bool confirmar_quitar_ = false;`:
```cpp
  protocolo::EstadoUpnp upnp_del_servidor_ = protocolo::EstadoUpnp::apagado;
```

## Reglas
Sin comentarios; nada de memcpy, strcpy, sprintf ni new/delete; textos visibles solo de lang/; tiene que compilar con /W4 /WX en VS2022 y en v141_xp (C++17 de VS2017). No cambies includes ni ninguna otra línea.

## Prueba
`tests/prueba_pantallas_red.cpp`: «Conexión: el estado y los pedidos tienen la forma del contrato» (sirve para compilar todo el programa).
