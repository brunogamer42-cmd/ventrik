# Pedido 66-13: `src/client/canal_voz.h` se prepara para el número de voz

Archivo: `src/client/canal_voz.h` (clase `CanalVoz`). Solo se AGREGA; lo demás queda letra por letra. No se cambia `canal_voz.cpp` (lo cambia otro pedido).

## Lo que se agrega

1. Include: `#include "common/protocol/relay.h"` junto a los otros `common/...` (da `protocolo::ControlUdp`).

2. Privado, después de `void contar(const protocolo::MedioBajada& bajada);`:

```cpp
  void apretar(Reloj::time_point ahora);
  void escuchar(Reloj::time_point ahora);
  void responder_control(const protocolo::ControlUdp& control);
```

3. Miembros, justo después de `red::PrioridadDeVoz prioridad_;` y ANTES de `std::unique_ptr<cifrado::SesionTls> sesion_;` (la sesión guarda un puntero a `enviar_`, así que `enviar_` tiene que destruirse después de ella):

```cpp
  cifrado::EnviarDatagrama enviar_;
  std::vector<std::uint8_t> salida_;
```

## Qué no hacer

- Nada de comentarios. No definas en el `.h` ninguna de las funciones nuevas.
- No cambies ni saques nada de lo que ya hay (constructor, `recibir`, `socket()`, demás miembros y su orden).
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX.
- Devolvé `src/client/canal_voz.h` entero.
