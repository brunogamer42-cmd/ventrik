# Pedido 69-S03: el tope general de códigos equivocados pasa a ser una opción

Archivo a devolver entero: `src/server/servidor.h`. No cambia ninguna firma.

## Qué cambiar (solo esto)

1. En `struct Opciones`, justo debajo de `std::chrono::seconds espera_maxima{300};`, agregar:
   `std::uint32_t codigos_malos_por_minuto = 200;`

Nada más: el uso va en otro pedido (`servidor.cpp`), que hoy usa una constante `kTopeDeCodigosMalos = 20` propia.

## Qué no hacer
- No tocar ninguna otra línea, include, miembro ni firma del archivo.
- Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete.

## Prueba
`tests/prueba_servidor_invitaciones.cpp`: los casos «Invitaciones: *» tienen que seguir pasando.
