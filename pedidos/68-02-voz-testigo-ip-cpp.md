# Pedido: el testigo de voz solo vale desde la IP del servidor (src/relay/voz_caminos.cpp)

Archivo: `src/relay/voz_caminos.cpp` (está entero en el contexto). Devolvelo entero. `src/relay/voz.h` ya tiene la sobrecarga de tres parámetros de `servidor_nuevo` y el campo `std::optional<red::Direccion> ip;` en `Camino`.

## Por qué

Quien ve pasar el testigo UDP de un servidor puede mandarlo desde otra IP y llevarse su voz. Desde ahora, si el relay sabe la IP del servidor (la de su conexión TLS), el testigo solo vale desde esa IP (cualquier puerto, por el NAT), y el eco solo vale desde la misma dirección a la que se mandó la ida.

## Qué cambiar

1. Escribí la sobrecarga nueva

```cpp
void VozDelRelay::servidor_nuevo(std::uint32_t servidor, const std::array<std::uint8_t, protocolo::kBytesTestigo>& testigo,
                                 const red::Direccion& ip)
```

   que hace lo mismo que la de dos parámetros y además deja `ip` guardada en el camino (nuevo o existente). Lo más corto: que llame a la de dos parámetros y después ponga `camino(servidor)->ip = ip;` (`camino(servidor)` ya existe y después de la llamada nunca da nullptr). La de dos parámetros queda como está: no toca `ip`.

2. En `VozDelRelay::control`, rama `TipoDeControlUdp::testigo`: después de `if (encontrado == nullptr) return Reenvio{};` agregá

```cpp
    if (encontrado->ip.has_value() && !red::misma_ip(origen, *encontrado->ip))
      return Reenvio{};
```

   (`red::misma_ip(const Direccion&, const Direccion&)` está en `common/red/red.h`, que ya llega por `relay/voz.h`; compara solo la IP, no el puerto). Así un testigo desde otra IP no cambia `candidato` ni recibe ida.

3. En la rama `TipoDeControlUdp::eco`, a la condición del `if` dentro del `for` agregale que `c->candidato.has_value() && *c->candidato == origen`. El eco que llegue desde otra dirección se ignora.

## Qué no hacer

- No cambies nada más: ni `servidor_fuera`, ni `vencer`, ni la rama `aviso`, ni el orden de las funciones.
- Sin comentarios. Sin includes nuevos salvo que no compile.
