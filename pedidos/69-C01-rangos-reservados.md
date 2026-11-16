# Pedido 69-C01: el filtro de direcciones rechaza rangos reservados

Archivo a devolver entero: `src/common/protocol/caminos.cpp`. No cambia ninguna firma ni `caminos.h`.

## Qué cambiar (solo esto)

1. En `static bool es_ipv4_aceptable(const red::Direccion& ip, const ReglasDeEnlace& reglas)`:
   - Rechazar siempre (devolver `false`, antes de mirar `propia` y aunque `reglas.permitir_esta_pc` sea true o la IP esté en `reglas.redes`):
     - `240.0.0.0/4`: `(ip.ipv4 >> 28) == 0xF` (esto ya incluye 255.255.255.255; el `if (ip.ipv4 == 0xFFFFFFFF)` que hay queda de más: reemplazarlo por esta regla).
     - `198.18.0.0/15`: `(ip.ipv4 >> 17) == (0xC612u >> 1)`.
     - `192.0.0.0/24`: `(ip.ipv4 >> 8) == 0xC00000u`.
   - El resto de las reglas queda igual y en el mismo orden (0/8, 127/8 con permitir_esta_pc, 224/4, privadas con `propia`).
   - NO rechazar los rangos de documentación 192.0.2/24, 198.51.100/24 ni 203.0.113/24: las pruebas los usan como direcciones públicas.

2. En `bool es_direccion_aceptable(const red::Direccion& direccion, const ReglasDeEnlace& reglas)`, en la parte IPv6, antes de la regla de `64:ff9b::/96` (la que llama a `ipv4_adentro(ip, 12)` con `0x00 0x64 0xFF 0x9B`):
   - Rechazar siempre Teredo `2001:0000::/32`: `ip.ipv6[0] == 0x20 && ip.ipv6[1] == 0x01 && ip.ipv6[2] == 0x00 && ip.ipv6[3] == 0x00`.
   - Rechazar siempre `64:ff9b:1::/48`: `ip.ipv6[0] == 0x00 && ip.ipv6[1] == 0x64 && ip.ipv6[2] == 0xFF && ip.ipv6[3] == 0x9B && ip.ipv6[4] == 0x00 && ip.ipv6[5] == 0x01`.
   - Ojo: `2001:0db8::/32` (documentación) y `2001:0001::/32`, `2001:0100::/32` siguen valiendo; `64:ff9b:0::/48` fuera de `/96` sigue valiendo como IPv6 común; `64:ff9b:2::` también.

## Qué no hacer
- No tocar ninguna otra función del archivo ni el orden de las demás reglas.
- Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete.
- Código común: nada de Windows nuevo.

## Prueba
`tests/prueba_caminos.cpp`, caso «Los rangos reservados no valen nunca en un enlace…» (más los casos de direcciones que ya existían, que tienen que seguir pasando; `[64:ff9b:1::7f00:1]` pasó de buena a mala).
