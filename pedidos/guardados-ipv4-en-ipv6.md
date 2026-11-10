# Pedido: una IPv4 metida en IPv6 se guarda y se busca como IPv4

Archivo: `src/client/guardados.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Son tres cambios chicos y nada más.

En `src/common/red/red.h` ya están (y `guardados.cpp` ya ve `red::`):

```cpp
bool operator==(const Direccion& a, const Direccion& b);
Direccion normalizada(const Direccion& direccion);
```

`red::normalizada` pasa una IPv4 metida en IPv6 (`::ffff:a.b.c.d`) a IPv4 con el mismo puerto; cualquier otra dirección vuelve igual.

## Por qué

Hoy `::ffff:192.168.0.153:7700` y `192.168.0.153:7700` son el mismo servidor, pero `programa.dat` los guarda como dos distintos y `buscar_guardado` con una no encuentra la otra.

## Cambio 1: `es_direccion_guardable`

Además de lo que ya pide, exige `red::normalizada(direccion) == direccion` (una dirección mapeada no es guardable). Por ejemplo, agregando `red::normalizada(direccion) == direccion &&` al principio de la expresión del `return`. Lo demás de la condición queda igual.

## Cambio 2: `recordar`

La **primera** línea de `bool recordar(Guardados& guardados, ServidorGuardado servidor)` pasa a ser

```cpp
  servidor.direccion = red::normalizada(servidor.direccion);
```

antes del `if (!es_valido(servidor))` (si se normalizara después, la validación del cambio 1 la rechazaría). Así busca y guarda la IPv4. El resto de la función queda igual.

## Cambio 3: `buscar_guardado`

Normalizá la dirección que recibe antes de comparar, una sola vez fuera de la lambda:

```cpp
  const red::Direccion buscada = red::normalizada(direccion);
```

y la lambda compara `servidor.direccion == buscada` (captura `&buscada` en vez de `&direccion`). El resto queda igual.

## Qué no hacer

- No cambies ninguna otra función (ni `poner_a_medias`, ni `recordar_bajada`, ni la lectura ni la escritura del archivo).
- No agregues comentarios.
- No escribas tu propia conversión de IPv6 a IPv4: usá `red::normalizada`.

## Prueba

`tests/prueba_guardados.cpp`, caso "Una IPv4 metida en IPv6 no se guarda así: recordar y buscar_guardado la pasan a IPv4", más los casos de guardados que ya estaban.
