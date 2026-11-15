# 67-03: «Anular» solo en las invitaciones que siguen andando (src/client/ui/invitar.cpp)

Devolvé `src/client/ui/invitar.cpp` entero. Un solo cambio, en `dibujar_invitaciones`, en el bucle `for (const auto& info : pantalla.activas)`:

Hoy el botón `boton_a_la_izquierda("##anular", t(Clave::invitar_anular), ...)` se dibuja en todas las filas que no están anuladas, también en las vencidas y en las gastadas. Tiene que dibujarse (y poder poner `pedido.anular = info.id`) solo si `se_puede_anular(info, ahora)`, la función de `client/ui/invitar.h`. `ahora` sale de `cliente::ahora_ms()` (`client/horas.h`, ya incluido), una sola vez antes del bucle (no una vez por fila).

Las filas vencidas o gastadas se siguen mostrando igual, solo sin el botón: el `ImGui::PushID`/`PopID` y el resto de la fila no cambian; si el botón no se dibuja, `derecha` queda como está (`x + ancho - px(10)`).

Sin comentarios. No cambies nada más.

Prueba: «Invitar gente se dibuja, crea, anula y copia*» (tests/prueba_pantallas.cpp): la invitación gastada (id 4, usos 1 de 1) ya no se puede anular.
