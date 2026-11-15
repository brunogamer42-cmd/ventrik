# Pedido 66-58: `src/client/ui/programa.cpp`, el programa entra por el relay

Archivo grande que ya existe: cambiá solo esto, con bloques BUSCAR/REEMPLAZAR. No toques nada más.

Ya existen:
- `client/relay_elegido.h` (nuevo):
```cpp
std::optional<protocolo::Camino> elegir_relay(const Guardados& guardados, const std::optional<protocolo::RelayConocido>& del_enlace, const ServidorGuardado* guardado);
std::optional<protocolo::RelayConocido> relay_para_codigo(const Guardados& guardados);
void recordar_relay(Guardados& guardados, const protocolo::RelayConocido& relay);
```
- `cliente::InvitacionLeida::relay` (`std::optional<protocolo::RelayConocido>`), y con lectura `codigo`, `leida.uso->codigo` es el código corto (`protocolo::CodigoCorto`).
- `cliente::OpcionesSesion::buscar_codigo` (`std::optional<protocolo::CodigoCorto>`) y `relay_del_codigo` (`std::optional<protocolo::RelayConocido>`).
- `cliente::IntentoDeConexion::por_relay` (`bool`) y `huella_del_codigo` (`std::optional<cifrado::Huella::Bytes>`).
- `cliente::OpcionesConexion::relay` (`std::optional<protocolo::Camino>`) y `sin_directos` (`bool`).
- `cliente::OpcionesHilo::relay` (`std::optional<protocolo::Camino>`).
- `PantallaInicio::relay_del_codigo` (`std::string`) y `PantallaServidor::por_relay` (`bool`).
- `ServidorGuardado::caminos.relay` (`std::optional<protocolo::RelayConocido>`) y `Guardados::relays` (`std::vector<protocolo::RelayConocido>`).

## 1. Include
Agregá `#include "client/relay_elegido.h"` junto a los otros `#include "client/..."` (después de `#include "client/prueba_de_audio.h"`).

## 2. Miembros
Justo después de `std::optional<cifrado::Huella::Bytes> reintentar_con_;` agregá:
```cpp
  std::optional<protocolo::RelayConocido> relay_de_entrada_;
  std::optional<protocolo::CodigoCorto> codigo_de_entrada_;
  std::optional<protocolo::Camino> relay_usado_;
```

## 3. `entrar_con_formulario()`
Después de `quien.invitacion = leida.uso;` agregá:
```cpp
    const auto para_codigo = leida.lectura == cliente::LecturaDeInvitacion::codigo && !direccion && !huella
                                 ? cliente::relay_para_codigo(guardados_)
                                 : std::nullopt;
    const auto relay = para_codigo ? para_codigo : leida.relay;
    const bool solo_relay = !direccion && relay.has_value();
```
En el `const Clave problema = ...` cambiá solo estas tres condiciones (el resto queda igual):
- `!direccion ? Clave::conectar_direccion_invalida` pasa a `!direccion && !solo_relay ? Clave::conectar_direccion_invalida`
- `!huella ? Clave::conectar_huella_invalida` pasa a `!huella && !para_codigo ? Clave::conectar_huella_invalida`
- `leida.huella && *leida.huella != huella->bytes() ? Clave::inicio_enlace_otra_huella` pasa a `leida.huella && huella && *leida.huella != huella->bytes() ? Clave::inicio_enlace_otra_huella`

Y la última línea, hoy `entrar(*direccion, *huella, std::move(quien), true);`, pasa a:
```cpp
    relay_de_entrada_ = relay;
    codigo_de_entrada_ = para_codigo ? std::optional<protocolo::CodigoCorto>(leida.uso->codigo) : std::nullopt;
    entrar(direccion.value_or(red::Direccion{}), huella.value_or(cifrado::Huella(cifrado::Huella::Bytes{})),
           std::move(quien), true);
```

## 4. `entrar(...)`
- Justo después de `reintentar_con_ = si_no_sigue;` agregá:
```cpp
    const auto relay = std::exchange(relay_de_entrada_, std::nullopt);
    const auto codigo = std::exchange(codigo_de_entrada_, std::nullopt);
```
- Justo después de `por_donde_ = pendiente_.direccion;` agregá `pendiente_.caminos.relay = relay;`.
- El bloque de hoy
```cpp
    if (const auto* guardado = cliente::buscar_guardado(guardados_, direccion);
        guardado != nullptr && cliente::conoce_huella(*guardado, huella.bytes())) {
```
pasa a
```cpp
    const cliente::ServidorGuardado* guardado = cliente::buscar_guardado(guardados_, direccion);
    if (guardado != nullptr && !cliente::conoce_huella(*guardado, huella.bytes())) {
      guardado = nullptr;
    }
    if (guardado != nullptr) {
```
con el mismo cuerpo de hoy (las 4 asignaciones y el `for` de `caminos.directos`, sin cambios).
- Justo después de cerrar ese `if` (antes de `opciones.conexion.atras = ...`) agregá:
```cpp
    opciones.conexion.relay = cliente::elegir_relay(guardados_, relay, guardado);
    opciones.conexion.sin_directos =
        direccion.puerto == 0 ||
        (opciones.conexion.relay && red::normalizada(opciones.conexion.relay->direccion) == pendiente_.direccion);
    relay_usado_ = codigo && relay ? std::optional<protocolo::Camino>(relay->camino) : opciones.conexion.relay;
    if (codigo) {
      opciones.buscar_codigo = codigo;
      opciones.relay_del_codigo = relay;
    }
```

## 5. `conectado(...)`
- En el bloque `if (intento.estado != cliente::EstadoConexion::conectado || !intento.presentado) {`, las dos líneas
```cpp
        poner(pantalla_.direccion, red::a_texto(pendiente_.direccion));
        poner(pantalla_.huella, cifrado::Huella(pendiente_.huella).a_texto());
```
quedan dentro de un `if (pendiente_.direccion.puerto != 0) { ... }` (las otras líneas del bloque no cambian).
- Justo después de `por_donde_ = intento.destino;` agregá:
```cpp
    if (intento.huella_del_codigo) {
      pendiente_.huella = *intento.huella_del_codigo;
    }
    if (pendiente_.direccion.puerto == 0) {
      pendiente_.direccion = red::normalizada(intento.destino);
    }
    const auto relay = pendiente_.caminos.relay;
```
- Justo después del `if (const auto* guardado = cliente::buscar_guardado(guardados_, pendiente_.direccion); guardado != nullptr && guardado->huella == pendiente_.huella) { ... pendiente_.caminos = guardado->caminos; }` (y antes de `if (canal_del_aviso_ != 0)`) agregá:
```cpp
    if (relay) {
      pendiente_.caminos.relay = relay;
    }
    if (pendiente_.caminos.relay) {
      cliente::recordar_relay(guardados_, *pendiente_.caminos.relay);
    }
```
- Justo después de `servidor_.direccion = red::a_texto(pendiente_.direccion);` agregá `servidor_.por_relay = intento.por_relay;`.

## 6. `opciones_de_archivos()`
Justo después de `opciones.huella = cifrado::Huella(pendiente_.huella);` agregá:
```cpp
    if (servidor_.por_relay) {
      opciones.relay = relay_usado_;
    }
```

## 7. Antes de dibujar Inicio
Justo antes de `Pedido pedido = dibujar_inicio(pantalla_, guardados_);` agregá:
```cpp
    pantalla_.relay_del_codigo = guardados_.relays.empty() ? std::string() : guardados_.relays.front().nombre;
```

Nada más cambia.

## Bordes
- Con `Ajuste::usar_relay` en 0, `elegir_relay` da nada y el programa no toca el relay (el código corto sí lo usa: lo decide `relay_para_codigo`).
- Nunca registres el código, la huella del código ni el relay.

Reglas: sin comentarios; nada de memcpy/strcpy/sprintf/new/delete; textos visibles solo de lang; sin animaciones; no cambies ninguna otra función.
