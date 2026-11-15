# 67-10: leer el tipo de red de Windows (src/server/firewall.cpp)

Devolvé `src/server/firewall.cpp` entero. Lo que no se nombra acá queda igual, letra por letra.

`firewall.h` ya declara:
```
enum class TipoDeRed : std::uint8_t { no_se_sabe, privada, publica };
TipoDeRed tipo_de_red_de(long perfiles);
TipoDeRed tipo_de_red();
```

Agregá las dos funciones al final del archivo, dentro de `namespace ventrik::servidor` (fuera del namespace anónimo), después de `atender_opciones_de_firewall`:

1. `TipoDeRed tipo_de_red_de(long perfiles)`: pura, sin Windows.
   - si `(perfiles & NET_FW_PROFILE2_PUBLIC) != 0` → `TipoDeRed::publica`;
   - si no, si `(perfiles & (NET_FW_PROFILE2_DOMAIN | NET_FW_PROFILE2_PRIVATE)) != 0` → `TipoDeRed::privada`;
   - si no → `TipoDeRed::no_se_sabe`.
2. `TipoDeRed tipo_de_red()`: con el mismo molde que `reglas_puestas` (que ya existe): `const ConCom com;` y `crear<INetFwPolicy2>(__uuidof(NetFwPolicy2))`. Si se creó, `long perfiles = 0;` y si `SUCCEEDED(politica->get_CurrentProfileTypes(&perfiles))` devolvé `tipo_de_red_de(perfiles)`. En cualquier otro caso (por ejemplo en Windows XP, que no tiene `INetFwPolicy2`) devolvé `TipoDeRed::no_se_sabe`. No pide permiso de administrador ni abre ventanas.

## Reglas
Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete. Reusá `ConCom` y `crear` (ya están en el namespace anónimo). No cambies otras funciones.

## Prueba
`tests/prueba_hostear_red.cpp`: «Tipo de red*».
