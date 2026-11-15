# Pedido 66-52: `src/client/sesion.cpp`, entrar con un código corto por el relay

Archivo grande que ya existe: cambiá solo esto, con bloques BUSCAR/REEMPLAZAR. No toques nada más.

Ya existen:
- En `sesion.h`: `OpcionesSesion::buscar_codigo` (`std::optional<protocolo::CodigoCorto>`), `OpcionesSesion::relay_del_codigo` (`std::optional<protocolo::RelayConocido>`), `IntentoDeConexion::por_relay` (`bool`, después de `destino`) y `IntentoDeConexion::huella_del_codigo` (`std::optional<cifrado::Huella::Bytes>`, el último campo).
- En `conexion.h`: `EstadoConexion::codigo_no_esta`, `EstadoConexion::sin_relay`, `OpcionesConexion::relay` (`std::optional<protocolo::Camino>`), `OpcionesConexion::sin_directos`, `ResultadoConexion::por_relay`.
- En `client/codigo_por_relay.h` (nuevo):
```cpp
enum class Busqueda { encontrado, no_esta, sin_relay };
struct CodigoEncontrado { Busqueda busqueda = Busqueda::sin_relay; cifrado::Huella::Bytes huella_servidor{}; };
CodigoEncontrado buscar_codigo(const protocolo::RelayConocido& relay, const protocolo::CodigoCorto& codigo,
                               std::chrono::milliseconds plazo, const red::Socket* cancelar);
```
- Textos en lang: `Clave::conectar_codigo_no_esta` y `Clave::conectar_sin_relay`.

## 1. Include
Agregá `#include "client/codigo_por_relay.h"` junto a los otros `#include "client/..."`.

## 2. En `std::string explicar(Idioma idioma, const IntentoDeConexion& intento)`
Agregá dos casos al `switch`, junto a los otros:
```cpp
    case EstadoConexion::codigo_no_esta: return std::string(texto(idioma, Clave::conectar_codigo_no_esta));
    case EstadoConexion::sin_relay: return std::string(texto(idioma, Clave::conectar_sin_relay));
```

## 3. En `void Sesion::correr()`
Justo antes de `auto resultado = conectar(destino_, huella_, quien_, conexion);` (después del bloque `if (quien_.tocar_llave) {...}`), agregá:
- Si `opciones_.buscar_codigo`:
  - Si `!opciones_.relay_del_codigo`: `publicar(IntentoDeConexion{EstadoConexion::sin_relay});`, borrá las cuatro cosas de `quien_` igual que más abajo (`contrasena.reset()`, `identidad.reset()`, `llaves.reset()`, `tocar_llave = nullptr`) y `return;`.
  - Si no: `const auto hallado = buscar_codigo(*opciones_.relay_del_codigo, *opciones_.buscar_codigo, conexion.tiempo_para_conectar + conexion.tiempo_para_saludar, conexion.cancelar);`
    - `Busqueda::no_esta`: lo mismo que arriba pero con `EstadoConexion::codigo_no_esta`.
    - `Busqueda::sin_relay`: lo mismo con `EstadoConexion::sin_relay`.
    - `Busqueda::encontrado`: `huella_ = cifrado::Huella(hallado.huella_servidor);`, `conexion.relay = opciones_.relay_del_codigo->camino;`, `conexion.sin_directos = true;`.
  - Para no repetir las 4 líneas de `quien_` tres veces, podés armar una lambda local `olvidar` y llamarla también donde hoy están esas 4 líneas (después del `conectar`).
- En el `publicar(IntentoDeConexion{...})` que sigue al `conectar`, agregá `resultado.por_relay` y después `opciones_.buscar_codigo ? std::optional<cifrado::Huella::Bytes>(huella_.bytes()) : std::nullopt` como los dos últimos valores, después de `destino_`.

Nada más cambia.

## Bordes
- Con `buscar_codigo` nunca se intenta un directo (`sin_directos = true`).
- No registres el código, ni la huella lenta, ni la huella encontrada.
- Si `cancelar` se dispara durante la búsqueda, `buscar_codigo` da `sin_relay` y se publica eso (no se cuelga).

Reglas: sin comentarios; nada de memcpy/strcpy/sprintf/new/delete; textos visibles solo de lang (las dos claves de arriba).
