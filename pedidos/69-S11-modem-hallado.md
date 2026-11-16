# Pedido 69-S11: el filtro del módem hallado por SSDP (solo la función)

Archivo a devolver entero: `src/server/upnp.cpp`. `upnp.h` ya declara:
`std::optional<std::string> host_del_modem_hallado(std::string_view url, std::uint32_t puerta);`

## Qué pasa hoy
`buscar_modem` sin URL explícita pregunta por SSDP y acepta la descripción de cualquier equipo de la red local que conteste con un host privado, incluso `127.x`. Este pedido solo agrega el filtro; usarlo va en el pedido 69-S12.

## Qué cambiar (solo esto)
Definir, justo después de `host_del_modem` (antes del `namespace {`), `std::optional<std::string> host_del_modem_hallado(std::string_view url, std::uint32_t puerta)`:
- `const std::optional<std::string> host = host_del_modem(url);` si no hay, `std::nullopt`.
- Leer otra vez el host con `red::leer_direccion(*host)` (es IPv4; `ipv4` está en orden de la máquina, `(ip >> 24) == 127u` es 127/8).
- Devolver `std::nullopt` si es 127/8, o si `puerta != 0` y la IP no es igual a `puerta`. Si no, devolver `host`.
- Con `puerta == 0` (no se supo la puerta de enlace) acepta cualquier IP privada menos 127/8.

## Qué no hacer
- No tocar `host_del_modem`, `modem_en`, `buscar_modem` ni ninguna otra función del archivo.
- Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete.

## Prueba
`tests/prueba_69_servidor_upnp.cpp`, caso «Filtro69S11 el modem hallado por SSDP no es 127 y tiene que ser la puerta de enlace».
