# Pedido: declarar los caminos de la primera invitación

Archivo: `src/client/invitacion.h` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Es **una sola línea nueva** y nada más.

## Cambio

Justo después de la línea

```cpp
std::vector<red::Direccion> direcciones_para_invitar(const std::vector<red::Placa>& placas, std::uint16_t puerto);
```

agregá esta línea:

```cpp
protocolo::Caminos caminos_de_primera(const protocolo::ConfigDeRed& config, const std::vector<red::Direccion>& directas);
```

## Qué no hacer

- No cambies ninguna otra línea, include ni declaración (`protocolo::Caminos` y `protocolo::ConfigDeRed` ya vienen de `common/protocol/caminos.h`, que ya está incluido).
- No agregues comentarios.
- No la definas acá: la definición va después en `invitacion.cpp`, en otro pedido. Esta línea sola compila y enlaza porque todavía nadie la llama.
