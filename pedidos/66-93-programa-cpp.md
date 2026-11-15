# Pedido 66-93: `src/client/ui/programa.cpp`, avisar a `recordar` si la conexión fue solo por relay

Archivo: `src/client/ui/programa.cpp` (está entero en el contexto; es muy grande). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Solo cambian las líneas de abajo: no cambies, ordenes, reformatees ni borres ninguna otra.

Contexto: en `conectado(const cliente::IntentoDeConexion& intento)`, `intento.por_relay` dice si se entró por un relay e `intento.destino` (`red::Direccion`) es adonde se conectó (con relay, la dirección del relay). `pendiente_.direccion` ya está normalizada. La conexión fue solo por relay cuando `intento.por_relay` y `red::normalizada(intento.destino) == pendiente_.direccion`. En `guardados.h` existe `bool recordar(Guardados& guardados, ServidorGuardado servidor, bool solo_por_relay);`.

## Cambio (líneas viejas enteras → líneas nuevas enteras)

Las líneas
```cpp
    if (cliente::recordar(guardados_, pendiente_)) {
      guardar();
    }
```
pasan a
```cpp
    if (cliente::recordar(guardados_, pendiente_,
                          intento.por_relay && red::normalizada(intento.destino) == pendiente_.direccion)) {
      guardar();
    }
```

Si usás bloques BUSCAR/FIN, cada BUSCAR tiene que ser la línea vieja entera, copiada tal cual de arriba.

Reglas: sin comentarios; no cambies includes ni ninguna otra línea; C++17 de VS 2017.
