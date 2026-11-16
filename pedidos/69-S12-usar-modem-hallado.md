# Pedido 69-S12: usar el filtro del módem hallado por SSDP

Archivo a devolver entero: `src/server/upnp.cpp`. Ya existe (arriba del `namespace {`):
`std::optional<std::string> host_del_modem_hallado(std::string_view url, std::uint32_t puerta);`

## Qué cambiar (solo esto)
1. En el `namespace {`, una función `std::uint32_t puerta_de_enlace()` que pide la ruta hacia internet con `GetBestRoute` de `iphlpapi` (existe en XP): `MIB_IPFORWARDROW fila{};`, destino `htonl(0x08080808u)`, origen `0`; si devuelve `NO_ERROR`, devuelve `ntohl(fila.dwForwardNextHop)`; si falla, `0`. Incluir `<winsock2.h>` antes de `<windows.h>` y `<iphlpapi.h>` después de `<windows.h>` (el proyecto ya enlaza `iphlpapi`).
2. `modem_en` recibe un segundo parámetro `std::optional<std::uint32_t> puerta`: si viene vacío usa `host_del_modem` como hoy (URL explícita de las opciones o de las pruebas, que puede ser 127.0.0.1); si trae valor usa `host_del_modem_hallado(url, *puerta)`. Lo mismo para el host de `controlURL`, que además tiene que ser igual al de la descripción, como hoy.
3. En `buscar_modem`: con URL explícita, `modem_en(descripcion_url.c_str(), std::nullopt)`; en el camino de SSDP, calcular `puerta_de_enlace()` una sola vez antes del bucle y llamar `modem_en(equipo->descURL, puerta)`.

## Qué no hacer
- No tocar `host_del_modem`, `host_del_modem_hallado` ni otras funciones.
- Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete.

## Prueba
`tests/prueba_upnp.cpp` (no se pasa de contexto, es grande): los casos «UPnP*», «trabajar_upnp*» y «El host del modem*», que usan un módem de prueba en 127.0.0.1 con URL explícita, tienen que seguir pasando; más «Filtro69S11*» de `tests/prueba_69_servidor_upnp.cpp`.
