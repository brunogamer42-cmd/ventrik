# Pedido 66-16: `src/relay/voz.cpp` comprueba con un control la dirección nueva de una persona

Archivo: `src/relay/voz.cpp`. `voz.h` ya declara (no se cambia): en `Numero` los campos `std::array<std::uint8_t, 32> ida{}`, `Instante ida_en{}`, `bool esperando_eco = false`; el privado `Reenvio comprobar(Numero& numero, std::uint64_t cual, const red::Direccion& origen, std::size_t largo, Instante ahora);` y el miembro `std::vector<std::uint8_t> control_;`. Constantes de `voz.h`: `kEsperaDeEco` (10 s).

Se usa:
- `common/protocol/relay.h`: `separar_numero` (da `{numero, resto}`), `std::optional<ControlUdp> leer_control_de_voz(gsl::span<const std::uint8_t> resto)`, `std::vector<std::uint8_t> armar_control_de_voz(std::uint64_t numero, const ControlUdp& control)` (vacío si no se pudo), `kBytesControlDeVoz` (= 42), `TipoDeControlUdp::ida_y_vuelta` / `eco`.
- `#include "common/cifrado/inicio.h"`: `int cifrado::aleatorio(void* contexto, unsigned char* salida, std::size_t largo);` (0 = bien).
- `#include "common/cifrado/huella.h"`: para comparar 32 bytes en tiempo constante, `cifrado::Huella(a) == cifrado::Huella(b)` (como hace `iguales` en `voz_caminos.cpp`, que no se ve desde acá).
- `cifrado::borrar(arreglo)` de `common/cifrado/secreto.h` (ya incluido).

## Idea

Hoy, si la voz de un número llega desde una dirección que no es la IP del puente, el relay le devuelve como mucho lo que recibió (1 a 1), para siempre. Ahora le manda UNA vez a esa dirección un control `[número][0x00][ida_y_vuelta][32 B al azar]` (nunca más largo que el datagrama que lo provocó); si la persona contesta `eco` con el mismo valor, desde esa misma dirección y antes de `kEsperaDeEco`, la dirección queda comprobada.

## `de_persona` nuevo

```cpp
  const auto separado = protocolo::separar_numero(datagrama);
  if (!separado) {
    return Reenvio{};
  }
  if (const auto control = protocolo::leer_control_de_voz(separado->resto)) {
    if (control->tipo == protocolo::TipoDeControlUdp::eco && numero.esperando_eco && numero.direccion &&
        *numero.direccion == origen && ahora - numero.ida_en < kEsperaDeEco &&
        cifrado::Huella(numero.ida) == cifrado::Huella(control->valor)) {
      numero.comprobada = true;
      numero.esperando_eco = false;
      cifrado::borrar(numero.ida);
    }
    return Reenvio{};
  }
  if (!parece_dtls(separado->resto)) {
    return Reenvio{};
  }
```
Después, igual que hoy (camino confirmado; si la dirección cambió: `direccion = origen`, `comprobada = red::misma_ip(origen, numero.ip_persona)`, contadores a 0), con UNA línea más dentro del cambio de dirección: `numero.esperando_eco = false;`. Después de sumar `recibidos` y poner `ultimo`:
```cpp
  if (!numero.comprobada && datagrama.size() >= protocolo::kBytesControlDeVoz) {
    const auto ida = comprobar(numero, separado->numero, origen, datagrama.size(), ahora);
    if (ida.destino) {
      return ida;
    }
  }
  return Reenvio{destino->confirmado, datagrama, numero.servidor, true};
```
(cuando sale el control, ese datagrama de voz no se reenvía: se pierde uno cada 10 s como mucho).

## `comprobar` nuevo

```cpp
  if (numero.esperando_eco && ahora - numero.ida_en < kEsperaDeEco) {
    return Reenvio{};
  }
  if (cifrado::aleatorio(nullptr, numero.ida.data(), numero.ida.size()) != 0) {
    return Reenvio{};
  }
  numero.ida_en = ahora;
  numero.esperando_eco = true;
  control_ = protocolo::armar_control_de_voz(cual, protocolo::ControlUdp{protocolo::TipoDeControlUdp::ida_y_vuelta, numero.ida});
  if (control_.empty() || control_.size() > largo) {
    return Reenvio{};
  }
  return Reenvio{origen, gsl::span<const std::uint8_t>(control_), numero.servidor, false};
```

Nada más cambia (`alta`, `baja`, `baja_del_puente`, `de_servidor`, el destructor de `Camino`).

## Qué no hacer

- Nada de comentarios. Nada de memcpy ni new/delete.
- Nunca registrar el número ni el valor de la ida (son secretos).
- No tocar `voz_caminos.cpp`.
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX.
- Devolvé `src/relay/voz.cpp` entero.
