# Pedido 66-54: `src/client/invitacion.cpp`, el relay que trae el enlace

Archivo que ya existe. Cambiá solo estas dos cosas, con bloques BUSCAR/REEMPLAZAR. No toques nada más.

Ya existen: `InvitacionLeida::relay` (`std::optional<protocolo::RelayConocido>`, en `invitacion.h`) y, en `common/protocol/caminos.h`, `std::vector<red::Direccion> protocolo::direcciones_para_invitar(const std::vector<red::Placa>& placas, std::uint16_t puerto);` con el mismo cuerpo que hoy tiene la de `cliente::` (se mudó ahí).

## 1. En `leer_invitacion`
Dentro del `if (auto* invitacion = std::get_if<protocolo::EnlaceDeInvitacion>(&*enlace)) {`, después de `resultado.huella = invitacion->huella;`, agregá:
```cpp
    resultado.relay = invitacion->caminos.relay;
```

## 2. `cliente::direcciones_para_invitar`
Reemplazá todo su cuerpo por una sola línea que reenvía:
```cpp
std::vector<red::Direccion> direcciones_para_invitar(const std::vector<red::Placa>& placas, std::uint16_t puerto) {
  return protocolo::direcciones_para_invitar(placas, puerto);
}
```
Si después de esto `<algorithm>` sigue usándose en el archivo (lo usa `leer_invitacion` con `std::all_of`), dejalo.

Reglas: sin comentarios; nada de memcpy/strcpy/sprintf/new/delete; no cambies ninguna otra función.
