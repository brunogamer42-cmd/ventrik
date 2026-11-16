# Pedido: entrar a un servidor que solo se alcanza por relay

Archivo: `src/client/ui/programa.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Es un solo cambio de un bloque; nada más.

## Dónde

En la función `entrar(...)` de la clase `Programa`, justo después de `opciones.conexion.relay = cliente::elegir_relay(guardados_, relay, guardado);`, estas tres líneas:

```cpp
    opciones.conexion.sin_directos =
        direccion.puerto == 0 ||
        (opciones.conexion.relay && red::normalizada(opciones.conexion.relay->direccion) == pendiente_.direccion);
```

## Cambio

Reemplazalas por:

```cpp
    opciones.conexion.sin_directos = cliente::solo_por_relay(pendiente_.direccion, opciones.conexion.relay, guardado);
    if (!opciones.conexion.sin_directos &&
        cliente::ajuste_o(guardados_, cliente::Ajuste::usar_relay, cliente::kUsarRelayDeFabrica) == 0) {
      opciones.conexion.relay.reset();
    }
```

`cliente::solo_por_relay(const red::Direccion&, const std::optional<protocolo::Camino>&, const ServidorGuardado*)` ya existe en `client/relay_elegido.h` (ya incluido). `cliente::ajuste_o`, `cliente::Ajuste::usar_relay` y `cliente::kUsarRelayDeFabrica` ya se usan en el archivo.

## Qué no hacer

- Ningún otro cambio, ni de formato.
- Sin comentarios.
