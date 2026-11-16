# Pedido 69-S01: el puente guarda las personas que todavía no pudo abrir

Archivo a devolver entero: `src/server/puente_relay.h`. No cambia ninguna firma.

## Qué cambiar (solo esto)

1. En la parte `private:` de `class PuenteRelay`, justo debajo de `std::map<protocolo::Pase32, Entregada> entregadas_;`, agregar el miembro:
   `std::vector<protocolo::RelayPersonaNueva> por_abrir_;`
2. En `void cerrar()`, justo debajo de `entregadas_.clear();`, agregar `por_abrir_.clear();`.

Nada más: el uso del miembro va en otro pedido (`puente_relay_personas.cpp`).

## Qué no hacer
- No tocar ninguna otra línea, include ni firma del archivo.
- Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete.

## Prueba
`tests/prueba_puente.cpp`: los casos «Puente relay*» y «Filtro66*» tienen que seguir pasando (el caso «Filtro69S01…» falla hasta el pedido siguiente).
