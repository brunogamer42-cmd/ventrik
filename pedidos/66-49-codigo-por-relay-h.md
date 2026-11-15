# Pedido 66-49: `src/client/codigo_por_relay.h` (nuevo), buscar un código corto en el relay

Archivo nuevo, solo declaraciones:

```cpp
#pragma once

#include <chrono>

#include "common/cifrado/huella.h"
#include "common/protocol/caminos.h"
#include "common/red/red.h"

namespace ventrik::cliente {

enum class Busqueda { encontrado, no_esta, sin_relay };

struct CodigoEncontrado {
  Busqueda busqueda = Busqueda::sin_relay;
  cifrado::Huella::Bytes huella_servidor{};
};

CodigoEncontrado buscar_codigo(const protocolo::RelayConocido& relay, const protocolo::CodigoCorto& codigo,
                               std::chrono::milliseconds plazo, const red::Socket* cancelar);

}
```

Exactamente eso: sin otras declaraciones, sin definiciones en línea, sin comentarios. (`cancelar` es del mismo tipo que `OpcionesConexion::cancelar` en `client/conexion.h`.) La definición va en `src/client/codigo_por_relay.cpp`, en otro pedido.
