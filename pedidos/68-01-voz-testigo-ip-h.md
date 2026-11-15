# Pedido: el camino de voz del relay recuerda la IP del servidor (src/relay/voz.h)

Archivo: `src/relay/voz.h` (está entero en el contexto). Devolvelo entero.

## Por qué

Hoy el relay acepta el testigo UDP de un servidor desde cualquier IP. Quien lo vea pasar (va en claro por UDP) puede mandarlo desde otra máquina, completar la ida y vuelta y llevarse la voz de ese servidor. El arreglo: el relay anota la IP de la conexión TLS del servidor y solo acepta el testigo desde esa IP. Este pedido es solo la declaración; la lógica va en `voz_caminos.cpp` y el uso en `consultas_anotar.cpp` (otros pedidos).

## Qué cambiar, y nada más

1. En la clase `VozDelRelay`, justo debajo de la declaración que ya está

```cpp
  void servidor_nuevo(std::uint32_t servidor, const std::array<std::uint8_t, protocolo::kBytesTestigo>& testigo);
```

agregá una segunda declaración (sobrecarga), sin valor por defecto:

```cpp
  void servidor_nuevo(std::uint32_t servidor, const std::array<std::uint8_t, protocolo::kBytesTestigo>& testigo,
                      const red::Direccion& ip);
```

2. En `struct Camino`, justo debajo de `std::optional<red::Direccion> candidato;`, agregá:

```cpp
    std::optional<red::Direccion> ip;
```

## Qué no hacer

- No cambies la declaración vieja de dos parámetros: la usan las pruebas y el fuzzing.
- No toques ninguna otra línea ni agregues includes (`red::Direccion` y `std::optional` ya se usan en el archivo).
- Sin comentarios.
