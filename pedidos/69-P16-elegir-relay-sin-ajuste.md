# Pedido: elegir_relay no mira el ajuste usar_relay

Archivo: `src/client/relay_elegido.cpp` (está entero en el contexto). Devolvelo **entero**. Cambiá solo la función `elegir_relay`.

## Cambio

Sacá del principio de `elegir_relay`:

```cpp
  if (ajuste_o(guardados, Ajuste::usar_relay, kUsarRelayDeFabrica) == 0) {
    return std::nullopt;
  }

```

Todo lo demás queda igual. (Ahora el ajuste lo mira quien conecta: un servidor que solo se alcanza por relay tiene que poder abrirse igual.)

## Qué no hacer

- Ningún otro cambio, ni de formato.
- Sin comentarios.
