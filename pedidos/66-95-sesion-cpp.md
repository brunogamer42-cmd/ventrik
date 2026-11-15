# Pedido 66-95: `src/client/sesion.cpp`, borrar el código buscado apenas se usa

Archivo que ya existe: devolvelo entero. Solo cambia `Sesion::correr`, en las dos partes de abajo; todo lo demás queda exactamente igual.

Contexto: `opciones_` ya no es `const` (`OpcionesSesion opciones_;` en sesion.h). `opciones_.buscar_codigo` es `std::optional<protocolo::CodigoCorto>` y `CodigoCorto` es `std::array<std::uint8_t, 8>`. `cifrado::borrar(gsl::span<std::uint8_t>)` (src/common/cifrado/secreto.h, ya incluido por la cadena de includes de sesion.h; si no, incluí `"common/cifrado/secreto.h"`) pone los bytes en cero sin que el compilador lo saque.

## Cambios
1. En la lambda `olvidar`, después de `quien_.tocar_llave = nullptr;`, agregá:
```cpp
    if (opciones_.buscar_codigo) {
      cifrado::borrar(*opciones_.buscar_codigo);
    }
```
2. Justo después de la llamada `const auto hallado = buscar_codigo(*opciones_.relay_del_codigo, *opciones_.buscar_codigo, ...);` (antes del primer `if (hallado.busqueda == ...)`), agregá:
```cpp
    cifrado::borrar(*opciones_.buscar_codigo);
```

## Qué no hacer
- No hagas `reset()` del optional: más abajo `opciones_.buscar_codigo ? ... : std::nullopt` tiene que seguir dando verdadero cuando se entró con código.
- No cambies ninguna otra línea. Nunca registres el código. Sin comentarios; C++17 de VS 2017.

## Corrección (después de la corrida 20261114-190834)
- Prohibido `const_cast`: escribir sobre un objeto `const` es comportamiento indefinido. `opciones_` ya NO es `const` en sesion.h, así que alcanza con `cifrado::borrar(*opciones_.buscar_codigo);` (un `std::array<std::uint8_t, 8>` se convierte solo a `gsl::span<std::uint8_t>`).
