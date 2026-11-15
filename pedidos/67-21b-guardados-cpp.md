# 67-21b: definir es_relay_valido (src/client/guardados.cpp)

Archivo: `src/client/guardados.cpp`. El archivo es grande: devolvé solo los bloques de cambios. Cambiá **solo** lo que dice acá; ninguna otra línea cambia.

Esta línea está en el archivo tal cual, una sola vez (es la primera función después del `namespace {` anónimo, que cierra con `}` en la línea anterior):

```cpp
LecturaGuardados leer_guardados(gsl::span<const std::uint8_t> datos, Guardados& guardados) {
```

Contexto: dentro del `namespace {` anónimo ya existe `bool es_relay_guardable(const protocolo::RelayConocido& relay)` (nombre válido o vacío, camino que se puede guardar y huella que no es todo ceros). `guardados.h` ya declara `bool es_relay_valido(const protocolo::RelayConocido& relay);` en `namespace ventrik::cliente`.

## Cambio

Justo antes de `LecturaGuardados leer_guardados(gsl::span<const std::uint8_t> datos, Guardados& guardados) {` (fuera del namespace anónimo) agregá:
```cpp
bool es_relay_valido(const protocolo::RelayConocido& relay) { return es_relay_guardable(relay); }

```

## Reglas
Sin comentarios; tiene que compilar con /W4 /WX en VS2022 y en v141_xp (C++17 de VS2017). No cambies ninguna otra línea.

## Prueba
`tests/prueba_lista_de_relays.cpp`: «Lista de relays: un relay con huella en cero o con un camino que no se puede guardar no vale».
