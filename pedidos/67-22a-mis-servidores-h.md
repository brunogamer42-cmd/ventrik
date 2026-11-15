# 67-22a: declarar ProcesoDelServidor::hay_byte (src/client/mis_servidores.h)

Archivo: `src/client/mis_servidores.h`. Cambiá **solo** lo que dice acá; ninguna otra línea cambia.

## Cambio

En `class ProcesoDelServidor`, justo después de la línea
```cpp
  std::optional<std::uint8_t> leer_byte() const;
```
agregá:
```cpp
  bool hay_byte() const;
```
Todavía no se define: la define el pedido siguiente en mis_servidores.cpp; nadie la llama todavía.

## Reglas
Sin comentarios; tiene que compilar con /W4 /WX en VS2022 y en v141_xp (C++17 de VS2017). No cambies ninguna otra línea.

## Prueba
`tests/prueba_hostear_red.cpp`: «Lanzar el servidor: las funciones nuevas tienen la firma del contrato» (sirve para compilar).
