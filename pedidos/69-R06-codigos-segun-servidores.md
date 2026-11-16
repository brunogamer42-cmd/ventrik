# Pedido 69-R06: el tope total de códigos cortos crece con la cantidad de servidores

Archivo a devolver entero: `src/relay/relay.cpp`. No cambia `relay.h`, `codigos.h` ni ninguna firma.

## Qué cambiar (solo esto)

En el constructor `Relay::Relay(cifrado::IdentidadServidor& identidad, OpcionesRelay opciones, RegistroDelRelay& registro)`, en la lista de inicialización, entre `puentes_(opciones_),` y `pruebas_(opciones_, Reloj::now()),`, agregar esta línea:
```cpp
      codigos_(64, 64 * opciones_.servidores),
```
`Codigos(std::size_t por_servidor, std::size_t en_total)`: hoy `codigos_` usa el constructor por defecto (64 y 2048), y con `--servidores` hasta 256, 32 servidores llenaban los 2048 y nadie más podía anotar códigos.

## Qué no hacer
- No tocar ninguna otra línea ni función del archivo.
- Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete.

## Prueba
`tests/prueba_69_relay_codigos.cpp`, caso «Arreglos 69 del relay: con mas servidores entran mas codigos cortos»; «relay codigos cortos…» y «Filtro6664…» de `tests/prueba_relay.cpp` tienen que seguir pasando.
