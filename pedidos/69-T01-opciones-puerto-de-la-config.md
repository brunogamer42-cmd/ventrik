# Pedido 69-T01: campo `puerto_de_la_config` en las opciones del servidor

Archivo a devolver entero: `src/server/servidor.h`. Solo cambia `struct Opciones` (línea 36). No cambia ninguna firma.

## Qué cambiar (solo esto)
Agregar, justo debajo de `red::Direccion escuchar{0, red::kPuertoPredeterminado};`, esta línea:

`bool puerto_de_la_config = false;`

## Qué no hacer
- No tocar nada más del archivo. Sin comentarios.

## Prueba
`tests/prueba_69_puerto_guardado.cpp`, caso «PuertoGuardado69: sin puerto_de_la_config se respeta el pedido» (hoy no compila porque falta el campo).
