# Pedido 66-03: control de voz en `src/common/protocol/relay.h`

Archivo: `src/common/protocol/relay.h`. Solo se agregan tres líneas; todo lo demás queda letra por letra.

## El cambio

Justo después de la línea de hoy

```cpp
std::optional<ControlUdp> leer_control_udp(gsl::span<const std::uint8_t> datos);
```

se agregan, en este orden:

```cpp
constexpr std::size_t kBytesControlDeVoz = kBytesNumeroDeVoz + 2 + kBytesValorDeSaludo;
std::vector<std::uint8_t> armar_control_de_voz(std::uint64_t numero, const ControlUdp& control);
std::optional<ControlUdp> leer_control_de_voz(gsl::span<const std::uint8_t> resto);
```

- Solo declaraciones: los cuerpos los escribe otro pedido en `relay.cpp`. No los definas en el `.h`.
- `kBytesControlDeVoz` vale 42 (8 + 2 + 32). Las constantes que usa ya existen más arriba en el mismo archivo.

## Qué no hacer

- Nada de comentarios. No toques ninguna otra línea ni los includes.
- No cambies `relay.cpp`.
- Devolvé `src/common/protocol/relay.h` entero.
