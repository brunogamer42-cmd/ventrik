# Pedido 66-43: `src/client/conexion_relay.cpp` (nuevo), abrir el camino al servidor por un relay

Archivo nuevo. Define una sola función, ya declarada en `src/client/conexion.h`:

```cpp
std::optional<red::Conectado> abrir_por_relay(const protocolo::Camino& relay, const cifrado::Huella& huella,
                                              const OpcionesConexion& opciones);
```

Va en `namespace ventrik::cliente`. Includes: `"client/conexion.h"`, `"common/protocol/relay.h"`, `<winsock2.h>` (antes que los demás de Windows; hace falta para `send`), y los de std que uses (`<chrono>`, `<vector>`, `<optional>`).

## Qué hace
Un relay es un intermediario: el programa abre TCP al relay, le manda un saludo binario de 34 bytes que dice "quiero el servidor con esta huella", y desde ahí el relay reenvía los bytes tal cual. El TLS lo hace después quien llama (no esta función).

1. Destinos:
   - Si `relay.tipo == protocolo::TipoDeCamino::nombre`: `red::resolver(relay.nombre, relay.direccion.puerto)`.
   - Si no: un vector con solo `relay.direccion`.
   - Si quedan vacíos, devolvé `std::nullopt`.
2. Conectá con `red::conectar_a_alguna(destinos, opciones.tiempo_para_conectar, opciones.cancelar, opciones.origen ? &*opciones.origen : nullptr)`. Si no conecta, `std::nullopt`.
3. Armá el saludo con `protocolo::armar_saludo(protocolo::SaludoBinario{protocolo::ClaseDeSaludo::puente, huella.bytes()})` (devuelve `std::array<std::uint8_t, protocolo::kBytesSaludoBinario>`).
4. Mandalo entero con un bucle de `send(static_cast<SOCKET>(conectado->socket.get()), reinterpret_cast<const char*>(saludo.data() + mandados), static_cast<int>(saludo.size() - mandados), 0)`:
   - si `send` devuelve > 0, sumá a `mandados`;
   - si devuelve `SOCKET_ERROR` con `WSAGetLastError() == WSAEWOULDBLOCK` (el socket no bloquea), esperá con `red::esperar(conectado->socket, false, true, falta, opciones.cancelar)`, donde `falta` es lo que queda hasta el límite, en `std::chrono::milliseconds` y nunca negativo; si no devuelve `red::Espera::lista`, `std::nullopt`;
   - cualquier otro error, o 0, `std::nullopt`.
   - El límite es `std::chrono::steady_clock::now() + opciones.tiempo_para_saludar`, tomado antes del bucle; si se pasa, `std::nullopt`.
5. Con los 34 bytes mandados, devolvé el `red::Conectado` (con `destino` = la dirección del relay que contestó).

## Bordes y fallas
- Nunca mandes un saludo cortado como si estuviera bien: si no salen los 34 bytes, `std::nullopt` (el socket se cierra solo al salir).
- No leas nada del socket.
- No registres nada.

Reglas: sin comentarios; nada de memcpy/strcpy/sprintf/new/delete; solo funciones de Windows que existan en XP (`send`, `WSAGetLastError`); no agregues otras funciones públicas; podés usar un namespace anónimo si te hace falta una ayuda.
