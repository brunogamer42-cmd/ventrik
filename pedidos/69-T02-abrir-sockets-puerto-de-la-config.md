# Pedido 69-T02: `abrir_sockets` usa el puerto guardado en la config de red

Archivo a devolver entero: `src/server/servidor_red.cpp`. Solo cambia `bool Servidor::abrir_sockets()`. No cambia ninguna firma. `Opciones::puerto_de_la_config` (bool, falso de fábrica) ya existe en `servidor.h`; `config_red_.puerto` (uint16) ya está cargado cuando se llama a `abrir_sockets`.

## Qué pasa hoy
Se usa siempre el puerto de `opciones_.escuchar`, aunque Hostear haya guardado otro en la config de red.

## Qué cambiar (solo esto)
1. Al principio, `const red::Direccion pedida = red::normalizada(opciones_.escuchar);` pasa a no ser `const`, y justo después:
   - si `opciones_.puerto_de_la_config && config_red_.puerto >= 1024`, `pedida.puerto = config_red_.puerto;`
   - `puerto_ = pedida.puerto;` (así, si no se puede abrir, `puerto()` dice el puerto que de verdad se intentó).
2. Todo lo demás de la función queda igual (ya usa `pedida.puerto`).

## Qué no hacer
- No tocar otra función. Sin comentarios.

## Prueba
`PuertoGuardado69*` en `tests/prueba_69_puerto_guardado.cpp` (los dos casos), más `*Servidor*red*` no hace falta.
