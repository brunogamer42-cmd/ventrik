# Pedido 69-S07: declarar la devolución de un uso de invitación

Archivo a devolver entero: `src/server/base.h`. No cambia ninguna firma existente.

## Qué cambiar (solo esto)

1. En `class Base`, justo debajo de la declaración de `ResultadoDeUso usar_invitacion(const std::array<std::uint8_t, 32>& hmac, bool es_codigo, const ClaveDeUsuario& quien, std::uint64_t ahora_ms);`, agregar:
   `bool devolver_invitacion(std::uint32_t id, const ClaveDeUsuario& quien);`

Nada más: la definición va en otro pedido (`base_invitaciones_uso.cpp`).

## Qué no hacer
- No tocar ninguna otra línea, include ni firma del archivo.
- Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete.

## Prueba
`tests/prueba_servidor_invitaciones.cpp`: los casos «Invitaciones: *» tienen que seguir pasando.
