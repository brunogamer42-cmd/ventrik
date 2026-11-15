# Pedido 66-89: `src/client/ui/programa.cpp`, buscar lo guardado con la huella del servidor

Archivo: `src/client/ui/programa.cpp` (está entero en el contexto; es muy grande). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Solo cambian las líneas de abajo: no cambies, ordenes, reformatees ni borres ninguna otra.

Contexto: `cliente::buscar_guardado` ahora tiene una versión de 3 argumentos, `buscar_guardado(Guardados&, const red::Direccion&, const cifrado::Huella::Bytes& huella)`, para que dos servidores detrás del mismo relay (misma dirección, otra huella) no se confundan. `pendiente_` y cada elemento de `guardados_.servidores` son `cliente::ServidorGuardado`, con los campos `direccion` y `huella` (`cifrado::Huella::Bytes`).

## Cambios (cada línea vieja → línea nueva)

1. En dos lugares (uno con `{` al final y otro con `;` al final), el texto
```cpp
sala_ ? cliente::buscar_guardado(guardados_, pendiente_.direccion) : nullptr
```
pasa a
```cpp
sala_ ? cliente::buscar_guardado(guardados_, pendiente_.direccion, pendiente_.huella) : nullptr
```

2. En todos los demás lugares donde aparece exactamente `cliente::buscar_guardado(guardados_, pendiente_.direccion)` (son cuatro: el `if (auto* guardado = ...)` junto a `cambiar_avisos(pendiente_.direccion, std::move(*pedido.avisos));`, el de `aplicar_personas`, el `cliente::ServidorGuardado* guardado = ...;` y el `if (const auto* guardado = ...;` que copia lo guardado a `pendiente_`), pasa a `cliente::buscar_guardado(guardados_, pendiente_.direccion, pendiente_.huella)`.

3. En la función que arma `pendiente_ = {red::normalizada(direccion), huella.bytes(), quien.nombre, 0, {}, 0};`, la línea
```cpp
    const cliente::ServidorGuardado* guardado = cliente::buscar_guardado(guardados_, direccion);
```
pasa a
```cpp
    const cliente::ServidorGuardado* guardado = cliente::buscar_guardado(guardados_, direccion, huella.bytes());
```

4. La función `cambiar_avisos` pasa a
```cpp
  void cambiar_avisos(red::Direccion direccion, cifrado::Huella::Bytes huella, cliente::AvisosDelServidor avisos) {
    cliente::normalizar(avisos, cliente::ahora_ms());
    if (auto* guardado = cliente::buscar_guardado(guardados_, direccion, huella)) {
      guardado->avisos = avisos;
      sin_guardar_ = true;
    }
    if (sala_ && direccion == pendiente_.direccion && huella == pendiente_.huella) {
      avisos_.ajustes(avisos);
      servidor_.avisos = pendiente_.avisos = std::move(avisos);
    }
  }
```

5. Las cuatro llamadas a `cambiar_avisos` pasan la huella como segundo argumento:
```cpp
      cambiar_avisos(guardados_.servidores[pedido.avisos->first].direccion, guardados_.servidores[pedido.avisos->first].huella,
                     std::move(pedido.avisos->second));
```
```cpp
        cambiar_avisos(pendiente_.direccion, pendiente_.huella, std::move(*pedido.avisos));
```
```cpp
      cambiar_avisos(guardados_.servidores[pedido.cual].direccion, guardados_.servidores[pedido.cual].huella,
                     std::move(*pedido.avisos));
```
```cpp
      cambiar_avisos(pendiente_.direccion, pendiente_.huella, servidor_.avisos);
```

## Lo que NO cambia
- `const auto* guardado = cliente::buscar_guardado(guardados_, direccion);` en `entrar_a_mio` (la dirección `0x7F000001`).
- `const auto* guardado = direccion ? cliente::buscar_guardado(guardados_, *direccion) : nullptr;` (el aviso).

Reglas: sin comentarios; nada de memcpy, strcpy, sprintf ni new/delete; textos visibles solo de lang/; tiene que compilar con /W4 /WX en VS2022 y en v141_xp (C++17 de VS2017). No cambies includes ni ninguna otra línea.

Si devolvés bloques BUSCAR/FIN, cada BUSCAR lleva líneas enteras (con su sangría), copiadas tal cual del archivo; nunca un pedazo de línea.
