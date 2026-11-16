# Pedido 69-S10: declarar el filtro del módem hallado por SSDP

Archivo a devolver entero: `src/server/upnp.h`. No cambia ninguna firma existente.

## Qué cambiar (solo esto)

1. Justo debajo de `std::optional<std::string> host_del_modem(std::string_view url);`, agregar la declaración:
   `std::optional<std::string> host_del_modem_hallado(std::string_view url, std::uint32_t puerta);`

Nada más: la definición va en otro pedido (`upnp.cpp`).

## Qué no hacer
- No tocar ninguna otra línea, include ni firma del archivo (`<cstdint>` ya está incluido).
- Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete.

## Prueba
`tests/prueba_upnp.cpp`: los casos «UPnP*» tienen que seguir pasando.
