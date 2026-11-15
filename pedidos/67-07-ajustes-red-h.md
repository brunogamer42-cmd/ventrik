# 67-07: lo que guarda la pantalla de Ajustes → Red (src/client/ui/ajustes.h)

Devolvé `src/client/ui/ajustes.h` entero. Solo cambia esto:

1. Agregá `#include "common/protocol/caminos.h"` junto a los otros includes de `common/`.
2. Al final de `struct PantallaAjustes`, después de `std::string carpeta_descargas;`, agregá exactamente:
   ```
   Campo enlace_relay{};
   std::optional<protocolo::RelayConocido> relay_por_confirmar;
   std::string error_relay;
   ```

Nada más cambia (ni `PedidoAjustes`, ni enums, ni funciones). Sin comentarios.

## Prueba
`tests/prueba_pantallas.cpp`: «En Ajustes, Descargas*» (tiene que seguir pasando).
