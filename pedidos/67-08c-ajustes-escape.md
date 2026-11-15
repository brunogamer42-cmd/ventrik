# 67-08c: Escape en la confirmación del relay no tiene que saltear la barra (src/client/ui/ajustes.cpp)

El archivo es grande: devolvé solo los bloques de cambios. Solo cambia `barra()`.

Hoy empieza así, y ese `return` deja el cuadro sin la barra de arriba:

```cpp
  void barra() {
    if (pantalla_.relay_por_confirmar && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
      pantalla_.relay_por_confirmar.reset();
      return;
    }
```

Cambiá esas cuatro líneas del `if` por `const bool confirmando = pantalla_.relay_por_confirmar.has_value();`. En la condición de Escape que ya calcula `pedido_.volver` (la que tiene `!pantalla_.eligiendo_tecla &&`), agregá `!confirmando &&`. Después de calcular `pedido_.volver` y antes del `if (pedido_.volver)` que ya está, agregá: si `confirmando && ImGui::IsKeyPressed(ImGuiKey_Escape, false)` → `pantalla_.relay_por_confirmar.reset();`. Nada más.

## Reglas
Sin comentarios. No toques otra función.

## Prueba
`tests/prueba_pantallas_red.cpp`: «Ajustes → Red: Escape en la confirmación*».
