# Pedido 66-46: `src/client/hilo_de_archivos.cpp`, los archivos van por el relay si la sala entró por ahí

Archivo grande que ya existe: cambiá solo esto, con un bloque BUSCAR/REEMPLAZAR. No toques nada más.

Ya existen: `OpcionesHilo::relay` (`std::optional<protocolo::Camino>`, en `hilo_de_archivos.h`) y, en `OpcionesConexion` (`conexion.h`), `std::optional<protocolo::Camino> relay;` y `bool sin_directos = false;`. Con los dos puestos, `abrir_conexion_de_archivos` abre la conexión por el relay en vez de ir directo.

En `bool HiloDeArchivos::conectar(const protocolo::Pase32& pase)`, después de `opciones.cancelar = &cancelar_.socket();` y antes de `std::uint8_t en_vuelo = 0;`, agregá:
```cpp
  if (opciones_.relay) {
    opciones.relay = *opciones_.relay;
    opciones.sin_directos = true;
  }
```
Nada más cambia.

Reglas: sin comentarios; no cambies includes ni ninguna otra función; nada de memcpy/strcpy/sprintf/new/delete.
