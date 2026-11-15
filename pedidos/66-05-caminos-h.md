# Pedido 66-05: `direcciones_para_invitar` en `src/common/protocol/caminos.h`

Archivo: `src/common/protocol/caminos.h`. Se agrega una sola declaración; todo lo demás queda letra por letra.

## El cambio

Justo después de la línea de hoy

```cpp
std::optional<Enlace> leer_enlace(std::string_view texto, const ReglasDeEnlace& reglas);
```

se agrega:

```cpp
std::vector<red::Direccion> direcciones_para_invitar(const std::vector<red::Placa>& placas, std::uint16_t puerto);
```

- Solo la declaración (namespace `ventrik::protocolo`, el mismo del archivo). El cuerpo lo escribe otro pedido en `caminos.cpp`.
- `red::Placa` y `red::Direccion` vienen de `common/red/red.h`, que ya está incluido. `<vector>` y `<cstdint>` también.

## Qué no hacer

- Nada de comentarios. No toques ninguna otra línea ni los includes.
- No cambies `caminos.cpp`.
- Devolvé `src/common/protocol/caminos.h` entero.
