# Pedido 66-06: `protocolo::direcciones_para_invitar` en `src/common/protocol/caminos.cpp`

Archivo: `src/common/protocol/caminos.cpp`. Se agrega una función al final, dentro del namespace `ventrik::protocolo` (antes de la `}` que lo cierra). Nada más cambia.

`caminos.h` ya la declara:

```cpp
std::vector<red::Direccion> direcciones_para_invitar(const std::vector<red::Placa>& placas, std::uint16_t puerto);
```

## Cuerpo

Es el mismo de `cliente::direcciones_para_invitar` en `src/client/invitacion.cpp` (que se queda como está; no lo toques), mudado tal cual:

```cpp
std::vector<red::Direccion> direcciones_para_invitar(const std::vector<red::Placa>& placas, std::uint16_t puerto) {
  std::vector<red::Direccion> resultado;
  for (const auto& placa : placas) {
    for (const auto& ip : placa.ips) {
      if (ip.para_invitar) {
        red::Direccion direccion = ip.red.direccion;
        direccion.puerto = puerto;
        const bool repetida = std::any_of(resultado.begin(), resultado.end(), [&direccion](const red::Direccion& existente) {
          return red::normalizada(existente) == red::normalizada(direccion);
        });
        if (!repetida) {
          resultado.push_back(direccion);
        }
      }
    }
  }
  return resultado;
}
```

- Toma solo las IP con `para_invitar`, les pone el puerto pedido y no repite (comparando normalizadas). Vacío si no hay placas o ninguna IP sirve.
- `<algorithm>` ya está incluido.

## Qué no hacer

- Nada de comentarios. No tocar las otras funciones del archivo.
- No cambiar `src/client/invitacion.cpp`.
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX.
- Devolvé `src/common/protocol/caminos.cpp` entero.
