# Pedido 69-R01: la cuota diaria dice cuánto lleva usado

Archivo a devolver entero: `src/relay/cuentas.h`. No cambia nada más del archivo.

## Qué cambiar (solo esto)

En `class CuotaDiaria`, en la parte `public:`, después de `bool agotada(Instante ahora) { ... }`, agregar exactamente esta función:

```cpp
  std::uint64_t usados(Instante ahora) {
    renovar(ahora);
    return usados_;
  }
```

## Qué no hacer
- No tocar ninguna otra clase ni función del archivo, ni los includes, ni el orden de los miembros.
- Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete.

## Prueba
`tests/prueba_relay_partes.cpp`: los casos «Las cuentas del relay…» y «La tabla de servidores del relay…» tienen que seguir pasando (la función nueva la usa el pedido 69-R03).
