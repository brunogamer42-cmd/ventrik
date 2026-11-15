# 67-21c: un enlace de relay que no se puede guardar no se acepta (src/client/lista_de_relays.h)

Archivo: `src/client/lista_de_relays.h`. Cambiá **solo** lo que dice acá; ninguna otra línea cambia.

Contexto: `cliente::es_relay_valido(const protocolo::RelayConocido&)` ya existe (declarada en `client/guardados.h`, que este archivo ya incluye): dice si el relay se puede guardar en programa.dat.

## Cambio

En `relay_de_enlace`, la línea
```cpp
  return conocido;
```
pasa a
```cpp
  return es_relay_valido(conocido) ? std::optional<protocolo::RelayConocido>(conocido) : std::nullopt;
```

## Reglas
Sin comentarios; tiene que compilar con /W4 /WX en VS2022 y en v141_xp (C++17 de VS2017). No cambies ninguna otra línea.

## Prueba
`tests/prueba_lista_de_relays.cpp`: «Lista de relays: un enlace ventrik://relay se lee y uno roto, de invitacion o con huella en cero no».
