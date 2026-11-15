# 67-04: las órdenes y la novedad de red en la sesión (src/client/sesion.h)

Devolvé `src/client/sesion.h` entero. Solo cambian los dos `std::variant`:

- `Novedad`: agregar `protocolo::ConfigDeRedDelServidor` al final de la lista (después de `protocolo::ListaDeInvitaciones`).
- `Orden`: agregar `protocolo::PedirConfigDeRed, protocolo::CambiarConfigDeRed, protocolo::EsperarPruebaDePuerto` después de `protocolo::AnularInvitacion` y antes de `protocolo::Pong`.

Los tres tipos ya existen en `common/protocol/pedidos.h` (ya incluido) y ya tienen su `armar_mensaje`. No cambies nada más. Sin comentarios.

Prueba: `tests/prueba_sesion_red.cpp`, «Sesión y red: las órdenes de red llegan al servidor y a quien no manda se le niegan».
