# 67-06: la lista de relays de Ajustes → Red (src/client/lista_de_relays.h, archivo nuevo)

Devolvé `src/client/lista_de_relays.h` entero, archivo nuevo, todo `inline` (no hay .cpp). Empieza con `#pragma once`.

Includes: `<algorithm>`, `<optional>`, `<string_view>`, `<variant>`, `"client/guardados.h"`, `"client/invitacion.h"` (trae `cliente::reglas_de_esta_pc()`), `"common/protocol/caminos.h"`.

Todo en `namespace ventrik::cliente`.

```
enum class AgregarRelay { agregado, repetido, lleno };
inline std::optional<protocolo::RelayConocido> relay_de_enlace(std::string_view texto);
inline AgregarRelay agregar_relay(Guardados& guardados, const protocolo::RelayConocido& relay);
inline bool quitar_relay(Guardados& guardados, const cifrado::Huella::Bytes& huella);
```

## relay_de_enlace
- `const auto enlace = protocolo::leer_enlace(texto, reglas_de_esta_pc());` (ya acepta espacios alrededor y minúsculas).
- Si no hay enlace, o no es un `protocolo::EnlaceDeRelay` (`std::get_if`), devolver `std::nullopt`.
- Armar el `protocolo::RelayConocido`: `camino` y `huella` del enlace; `nombre` = `camino.nombre` si `camino.tipo == protocolo::TipoDeCamino::nombre` y su largo es `<= protocolo::kMaximoBytesNombreRelay`; si no, vacío.

## agregar_relay
- Si ya hay uno en `guardados.relays` con la misma `huella`: `repetido` (no cambia nada).
- Si `guardados.relays.size() >= protocolo::kMaximoRelays`: `lleno` (no cambia nada).
- Si no: `push_back` al final y `agregado`.

## quitar_relay
- Borra el que tenga esa huella (`std::find_if` + `erase`) y devuelve verdadero; si no estaba, falso.

## Reglas
Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete. No toques otros archivos.

## Prueba
`tests/prueba_lista_de_relays.cpp`: «Lista de relays*».
