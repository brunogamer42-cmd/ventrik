# Pedido 66-44: `src/client/conexion.cpp`, entrar por el relay cuando el directo no contesta

Archivo grande que ya existe: cambiá solo esto, con bloques BUSCAR/REEMPLAZAR. No toques nada más.

Ya existen (en `src/client/conexion.h`): `OpcionesConexion::relay` (`std::optional<protocolo::Camino>`), `OpcionesConexion::sin_directos` (`bool`), `ResultadoConexion::por_relay` (`bool`) y
`std::optional<red::Conectado> abrir_por_relay(const protocolo::Camino& relay, const cifrado::Huella& huella, const OpcionesConexion& opciones);`
(definida en `src/client/conexion_relay.cpp`: abre TCP al relay y le manda el saludo; devuelve el socket y la dirección del relay). Después del saludo, el relay reenvía los bytes tal cual, así que el TLS de siempre, con la huella exigida del servidor, anda igual por ese socket.

## 1. En `conectar` (hoy, :238-246)
Hoy:
```cpp
  std::vector<red::Direccion> destinos{destino};
  destinos.insert(destinos.end(), opciones.otras.begin(), opciones.otras.end());
  auto ganado = red::conectar_a_alguna(destinos, opciones.tiempo_para_conectar, opciones.cancelar,
                                       opciones.origen ? &*opciones.origen : nullptr);
  if (!ganado) {
    resultado.estado = EstadoConexion::sin_respuesta;
    return resultado;
  }
  resultado.destino = ganado->destino;
```
Tiene que quedar:
- `std::optional<red::Conectado> ganado;`
- Si `!opciones.sin_directos`: arma `destinos` y llama a `red::conectar_a_alguna` igual que hoy, guardando en `ganado`.
- Si `!ganado && opciones.relay`: `ganado = abrir_por_relay(*opciones.relay, huella, opciones);` y, si salió, `resultado.por_relay = true;`.
- Si `!ganado`: `sin_respuesta` y return, igual que hoy.
- `resultado.destino = ganado->destino;` igual que hoy (por el relay queda la dirección del relay).
Lo que sigue (TLS con `tls.exigir_huella(huella)`, apretón, presentación) no cambia.

## 2. En `abrir_conexion_de_archivos` (hoy, :389-393)
Hoy:
```cpp
  red::Socket nuevo = red::conectar(destino, opciones.tiempo_para_conectar, opciones.cancelar,
                                    opciones.origen ? &*opciones.origen : nullptr);
  if (!nuevo.valido()) {
    return nullptr;
  }
```
Tiene que quedar: si `opciones.relay && opciones.sin_directos`, `auto por_relay = abrir_por_relay(*opciones.relay, huella, opciones);` y `nuevo = std::move(por_relay->socket)` si salió (si no, `nuevo` queda inválido); si no, `red::conectar(...)` igual que hoy. El `if (!nuevo.valido()) return nullptr;` queda.

## Bordes
- Con `sin_directos` y sin `relay`: `sin_respuesta` sin intentar nada.
- Nunca se usa el relay si el directo conectó.
- No registres nada; no cambies `interpretar_saludo`, `interpretar_presentacion` ni las ayudas del namespace anónimo.

Reglas: sin comentarios; nada de memcpy/strcpy/sprintf/new/delete; no agregues includes salvo que hagan falta (`<optional>` ya está).
