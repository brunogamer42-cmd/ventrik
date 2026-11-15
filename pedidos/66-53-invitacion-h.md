# Pedido 66-53: `src/client/invitacion.h`, el relay que trae el enlace

Archivo que ya existe: devolvelo entero, con solo este cambio. No toques nada más.

En `struct InvitacionLeida`, después de `std::shared_ptr<const protocolo::UsarInvitacion> uso;`, agregá:
```cpp
  std::optional<protocolo::RelayConocido> relay;
```
(`protocolo::RelayConocido` ya llega por `common/protocol/caminos.h`, que está incluido; `<optional>` también.) Lo llena `leer_invitacion` en otro pedido.

Reglas: sin comentarios; no cambies includes ni ninguna otra declaración.
