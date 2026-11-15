# 67-09: el tipo de red en el firewall (src/server/firewall.h)

Devolvé `src/server/firewall.h` entero. Lo que no se nombra acá queda igual, letra por letra.

1. Justo después de `enum class EstadoDelFirewall { puestas, faltan, apagado, no_se_sabe };` agregá:
   `enum class TipoDeRed : std::uint8_t { no_se_sabe, privada, publica };`
2. Justo después de la declaración de `reglas_puestas(...)` agregá, en este orden:
   - `TipoDeRed tipo_de_red_de(long perfiles);`
   - `TipoDeRed tipo_de_red();`

## Reglas
Sin comentarios. No cambies nada más (ni includes, ni el orden, ni las otras declaraciones).

## Prueba
`tests/prueba_hostear_red.cpp`: «Tipo de red: las funciones tienen la firma del contrato» (solo revisa las firmas; las funciones se escriben en otro pedido).
