# Pedido 66-19: `Base::huellas_lentas` en `src/server/base_invitaciones.cpp`

Archivo: `src/server/base_invitaciones.cpp`. Solo se AGREGA; lo que hay queda letra por letra.

Declarado en server/base.h (ya existe):

```cpp
struct HuellaLentaGuardada {
  std::array<std::uint8_t, protocolo::kBytesHuellaLenta> huella_lenta{};
  std::uint64_t vence_ms = 0;
};
  std::vector<HuellaLentaGuardada> huellas_lentas(const cifrado::Huella::Bytes& relay, std::uint64_t ahora_ms);
```

La tabla `invitaciones` tiene las columnas `huella_lenta BLOB` y `relay_lenta BLOB` (pueden ser NULL), además de `id`, `creada` y `vence`.

## Lo que se agrega

1. En el namespace anónimo, después de `kSelectBuscarCodigo`, una consulta armada con el `kActiva` que ya existe (su `?1` es la hora):

```cpp
const std::string kSelectHuellasLentas =
    std::string("SELECT huella_lenta, vence FROM invitaciones WHERE relay_lenta = ?2 AND length(huella_lenta) = 32 AND (") +
    kActiva + ") ORDER BY creada DESC, id DESC LIMIT ?3";
```

2. `Base::huellas_lentas`, al final del archivo (antes del cierre del namespace), con la misma forma que `Base::invitaciones`:
   - si `!es_su_hilo()`, devuelve `{}`;
   - `const std::uint64_t a = std::min(ahora_ms, kMaximoMs);` enlaza `?1 = a`, `?2 = relay` (con `.bytes`) y `?3 = protocolo::kMaximoInvitaciones`;
   - por cada fila: un `HuellaLentaGuardada h;` la columna 0 se lee con `consulta.columna_bytes(0, h.huella_lenta)` (exige 32 B exactos) y la columna 1 con `consulta.columna_entero(1)`, que tiene que ser `>= 0`. Si alguna de las dos no cumple, esa fila se salta; si cumplen, `h.vence_ms` toma ese valor y `h` va al resultado;
   - si el último `paso()` no es `SQLITE_DONE`, devuelve `{}`.

## Qué no hacer

- Nada de comentarios. No cambies `kColumnas`, `kActiva`, `leida` ni las funciones que hay.
- Nunca registres la huella lenta (es secreta).
- Devolvé `src/server/base_invitaciones.cpp` entero.
