# Pedido 66-15: `src/relay/voz.h` se prepara para comprobar direcciones nuevas

Archivo: `src/relay/voz.h` (clase `VozDelRelay`). Solo se AGREGA; lo demás queda letra por letra. No se cambian `voz.cpp` ni `voz_caminos.cpp`.

## Lo que se agrega

1. En `struct Numero`, después de `bool comprobada = false;`:

```cpp
    std::array<std::uint8_t, protocolo::kBytesValorDeSaludo> ida{};
    Instante ida_en{};
    bool esperando_eco = false;
```

2. Privado, después de la declaración de `de_persona`:

```cpp
  Reenvio comprobar(Numero& numero, std::uint64_t cual, const red::Direccion& origen, std::size_t largo, Instante ahora);
```

3. Miembro, después de `std::array<std::uint8_t, 41> respuesta_{};`:

```cpp
  std::vector<std::uint8_t> control_;
```

## Qué no hacer

- Nada de comentarios. No definas `comprobar` en el `.h`.
- No cambies ni saques nada de lo que ya hay.
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX.
- Devolvé `src/relay/voz.h` entero.
