# Pedido 66-20: declaración de `sumar_huella_lenta` en `src/server/invitaciones.h`

Archivo: `src/server/invitaciones.h`. Solo se AGREGA una declaración; lo demás queda letra por letra.

Al final del namespace `ventrik::servidor`, después de la declaración de `invitacion_nueva`:

```cpp
void sumar_huella_lenta(InvitacionNueva& nueva, const protocolo::CodigoCorto& codigo, const protocolo::ConfigDeRed& red);
```

`InvitacionNueva` viene de server/base.h, `CodigoCorto` de common/protocol/pedidos.h y `ConfigDeRed` de common/protocol/caminos.h (ya incluidos).

## Qué no hacer

- Nada de comentarios, ningún include nuevo, no la definas en el `.h` (el cuerpo va en invitaciones.cpp, otro pedido).
- Devolvé `src/server/invitaciones.h` entero.
