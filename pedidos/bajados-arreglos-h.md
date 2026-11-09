# Pedido: bajados.h, miembros para los arreglos de la revisión

Archivo: `src/client/bajados.h` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Solo se agregan un include, tres miembros privados y una función privada.

## Por qué

La revisión de seguridad pidió: no repetir una comprobación que ya está en curso, que una comprobación para abrir pase delante de la que corre por detrás (cortándola y volviéndola a poner en la cola), guardar `programa.dat` una sola vez cuando el comprobador termina, y que una bajada nueva en una ruta deje sin valor a la vieja que tenía esa misma ruta. Las funciones se definen en otra corrida, en `bajados.cpp`.

## Cambios, y nada más

1. `#include <optional>` entre `<mutex>` y `<string>`.
2. En `class Comprobador`, sección `private`, justo después de `std::vector<ResultadoDeComprobacion> listos_;`:

```cpp
  std::optional<PedidoDeComprobacion> en_curso_;
```

   y justo después de `std::atomic<bool> seguir_{true};`:

```cpp
  std::atomic<bool> para_abrir_esperando_{false};
```

3. En `class Recordados`, sección `private`, justo después de `void poner(VistaDeArchivo vista);`:

```cpp
  std::vector<protocolo::IdArchivo> pisadas_por(const VistaDeArchivo& vista);
```

   y justo después de `std::vector<std::uint32_t> anotadas_;`:

```cpp
  bool guardar_pendiente_ = false;
```

## Qué no hacer

- No cambies nada más: ni el orden de los miembros que ya están, ni las funciones públicas, ni `poner`.
- Sin comentarios, sin tabulaciones.

## Prueba

`tests/prueba_bajados_tipos.cpp` y las de `tests/prueba_bajados.cpp` que ya pasan: todo tiene que seguir compilando y andando igual (las funciones nuevas todavía no se usan).
