# 67-21a: declarar es_relay_valido (src/client/guardados.h)

Archivo: `src/client/guardados.h`. Cambiá **solo** lo que dice acá; ninguna otra línea cambia.

## Cambio

Justo después de la línea
```cpp
bool es_tecla_valida(std::uint8_t tecla);
```
agregá:
```cpp
bool es_relay_valido(const protocolo::RelayConocido& relay);
```
(`protocolo::RelayConocido` ya se usa en este archivo, en `Guardados::relays`.) Todavía no se define: la define el pedido siguiente en guardados.cpp; nadie la llama todavía.

## Reglas
Sin comentarios; tiene que compilar con /W4 /WX en VS2022 y en v141_xp (C++17 de VS2017). No cambies ninguna otra línea.

## Prueba
`tests/prueba_lista_de_relays.cpp`: «Lista de relays: agregar, repetido por huella, lleno y quitar» (sirve para compilar).
