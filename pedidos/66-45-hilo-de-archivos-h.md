# Pedido 66-45: `src/client/hilo_de_archivos.h`, el relay para los archivos

Archivo que ya existe: devolvelo entero, con solo este cambio. No toques nada más.

En `struct OpcionesHilo`, justo después de `cifrado::Huella huella{cifrado::Huella::Bytes{}};`, agregá:
```cpp
  std::optional<protocolo::Camino> relay;
```
(`protocolo::Camino` ya llega por `client/conexion.h`, que incluye `common/protocol/caminos.h`; `<optional>` ya está). Si está puesto, las conexiones de archivos van por ese relay (lo usa `hilo_de_archivos.cpp` en otro pedido). Viene puesto solo si la conexión principal entró por el relay.

Reglas: sin comentarios; no cambies includes ni ninguna otra declaración.
