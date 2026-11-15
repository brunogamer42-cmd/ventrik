# Pedido 66-47: `src/client/relay_elegido.h` (nuevo), qué relay usa el programa

Archivo nuevo, solo declaraciones:

```cpp
#pragma once

#include <optional>

#include "client/guardados.h"
#include "common/protocol/caminos.h"

namespace ventrik::cliente {

std::optional<protocolo::Camino> elegir_relay(const Guardados& guardados,
                                              const std::optional<protocolo::RelayConocido>& del_enlace,
                                              const ServidorGuardado* guardado);
std::optional<protocolo::RelayConocido> relay_para_codigo(const Guardados& guardados);
void recordar_relay(Guardados& guardados, const protocolo::RelayConocido& relay);

}
```

Exactamente eso: sin otras declaraciones, sin definiciones en línea, sin comentarios. Las definiciones van en `src/client/relay_elegido.cpp`, en otro pedido.
