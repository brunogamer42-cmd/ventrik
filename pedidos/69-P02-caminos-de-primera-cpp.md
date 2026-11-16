# Pedido: definir los caminos de la primera invitación

Archivo: `src/client/invitacion.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales.

## Para qué

La primera invitación, la que se arma al terminar el asistente de Hostear, tiene que llevar los mismos caminos que las invitaciones que arma el servidor después: si el host marcó "Ocultar mi IP", ninguna IP directa; si eligió usar relay, el relay elegido.

## Cambio

En `src/client/invitacion.h` ya está declarada:

```cpp
protocolo::Caminos caminos_de_primera(const protocolo::ConfigDeRed& config, const std::vector<red::Direccion>& directas);
```

Definila en `invitacion.cpp`, dentro de `namespace ventrik::cliente`, después de `direcciones_para_invitar` (al final del namespace). Qué hace:

1. Arranca con un `protocolo::Caminos` vacío.
2. Si `config.ocultar_ip` es `false`: recorre `directas` en orden y agrega cada una a `directos` como `protocolo::Camino{tipo, direccion, {}}`, con `tipo` = `protocolo::TipoDeCamino::ipv4` si `direccion.familia == red::Familia::ipv4` y `protocolo::TipoDeCamino::ipv6` si no. Saltea las repetidas (dos son la misma si `red::normalizada(a) == red::normalizada(b)`) y para cuando ya hay `protocolo::kMaximoCaminosDirectos`.
3. Si `config.usar_relay` es `true` y `config.relays` no está vacío: `relay = config.relays.front()`.
4. Devuelve los caminos.

Si `config.ocultar_ip` es `true`, `directos` queda vacío aunque `directas` traiga direcciones.

Para no repetir código: el bucle del paso 2 es el mismo que ya está dentro de `enlace_para_compartir` (el que agrega `extra`). Podés sacarlo a una función auxiliar en un `namespace {}` (por ejemplo `void sumar_directas(protocolo::Caminos& caminos, const std::vector<red::Direccion>& directas)`) y usarla en los dos lugares, siempre que `enlace_para_compartir` siga haciendo exactamente lo mismo que hoy (solo agrega `extra` si los caminos no traen directos ni relay).

## Qué no hacer

- No toques `invitacion.h` ni ninguna otra función.
- Sin comentarios.
- Sin memcpy, strcpy, sprintf ni new/delete.

## La prueba que tiene que pasar (va en tests/prueba_invitacion.cpp)

```cpp
TEST_CASE("Caminos de la primera invitacion: Ocultar mi IP deja solo el relay y sin relay van las IP de la PC") {
  RelayConocido relay;
  relay.nombre = "relay.ejemplo.org";
  relay.camino = Camino{TipoDeCamino::ipv4, dir("200.9.9.9:7710"), {}};
  relay.huella.fill(0x22);
  ConfigDeRed config;
  config.usar_relay = true;
  config.ocultar_ip = true;
  config.relays = {relay};
  const std::vector<ventrik::red::Direccion> directas{dir("192.168.1.5:7700"), dir("192.168.1.5:7700"),
                                                      dir("192.168.1.6:7700"), dir("192.168.1.7:7700"),
                                                      dir("192.168.1.8:7700"), dir("192.168.1.9:7700")};
  const auto oculto = ventrik::cliente::caminos_de_primera(config, directas);
  CHECK(oculto.directos.empty());
  REQUIRE(oculto.relay.has_value());
  CHECK(oculto.relay->nombre == relay.nombre);
  CHECK(oculto.relay->camino.direccion == dir("200.9.9.9:7710"));
  const auto texto = enlace_para_compartir(secreto_de_prueba(), huella_de_prueba(), oculto, directas);
  REQUIRE_FALSE(texto.empty());
  CHECK(leer_invitacion(texto, reglas_con("192.168.1.0:1", 24)).direcciones.empty());

  config.ocultar_ip = false;
  const auto a_la_vista = ventrik::cliente::caminos_de_primera(config, directas);
  REQUIRE(a_la_vista.directos.size() == kMaximoCaminosDirectos);
  CHECK(a_la_vista.directos[0].tipo == TipoDeCamino::ipv4);
  CHECK(a_la_vista.directos[0].direccion == dir("192.168.1.5:7700"));
  CHECK(a_la_vista.directos[1].direccion == dir("192.168.1.6:7700"));
  CHECK(a_la_vista.relay.has_value());

  config.usar_relay = false;
  CHECK_FALSE(ventrik::cliente::caminos_de_primera(config, directas).relay.has_value());
  config.usar_relay = true;
  config.relays.clear();
  CHECK_FALSE(ventrik::cliente::caminos_de_primera(config, directas).relay.has_value());
  CHECK(ventrik::cliente::caminos_de_primera(config, {}).directos.empty());
}
```
