# 67-17b2: el panel «Desde internet», parte 2: Probar y las casillas (src/client/ui/hostear_internet.cpp)

El archivo ya existe con las ayudas (`con_puerto`, `Senal`, `fila`, `casilla_viva`, `caja_y_filas`) y `dibujar_desde_internet`, que hoy es solo `return caja_y_filas(idioma, red, cambio, caja, x, y, ancho);`. Todo eso queda igual, letra por letra, salvo el cuerpo de `dibujar_desde_internet`: ahí `y = caja_y_filas(idioma, red, cambio, caja, x, y, ancho);` y después los pasos de abajo, que empiezan en esa `y`. Lo nuevo en menos de 110 líneas, sin líneas vacías de más.

Adentro de `dibujar_desde_internet`: textos con `texto(idioma, Clave::...)` (abreviá con una lambda `t`). Notas con `escribir_envuelto(donde, texto, color, ancho, medida::letra_chica)` y su alto con `alto_envuelto(texto, ancho, medida::letra_chica)`. `const bool hay_relay = !red.config.relays.empty();`

3. `px(4)` más abajo, el botón, con `ImGui::SetCursorScreenPos` y alto `px(36)`, ancho `ancho_boton(texto, Estilo::biselado)`, id `"##probar_internet"`: si `!hay_relay` → `apagado(t(hostear_red_sin_relays), ...)` con el botón `hostear_red_probar` adentro; si `red.probando` → el mismo con `hostear_red_probando` entre `ImGui::BeginDisabled()` y `ImGui::EndDisabled()`; si no → `if (boton(...)) cambio.probar = true;`. Si `!hay_relay`, `px(44)` debajo del botón la nota `hostear_red_sin_relays` en `color::amarillo`.
4. `px(12)` más abajo, la nota `hostear_red_cgnat` en `color::apagado`.
5. `px(14)` más abajo, la casilla `hostear_red_usar_relay` con `casilla_viva(..., red.config.usar_relay, hay_relay, t(hostear_red_sin_relays))`; si da `true`: `if (!red.config.usar_relay) red.config.ocultar_ip = false;` y `cambio.cambio = true`. `px(30)` más abajo, `hostear_red_ocultar_ip` con `casilla_viva(..., red.config.ocultar_ip, hay_relay && red.config.usar_relay, t(hostear_red_sin_relays))`; si da `true` → `cambio.cambio = true`.
6. Si `red.tipo == servidor::TipoDeRed::publica`: `px(36)` más abajo la nota `hostear_red_publica` en `color::amarillo` y debajo (`px(8)`) la casilla `hostear_red_abrir_publicas` con `casilla_viva(..., red.config.abrir_en_redes_publicas, true, {})`; si da `true` → `cambio.cambio = true`.
7. Devuelve la `y` del final (`px(26)` debajo de la última casilla).

Cada clave de arriba va con `Clave::` delante y con ese nombre exacto (todas existen): no inventes otras.

## Reglas
Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete. Usá solo funciones que ya existen (`piezas.h`, `textos.h`, `red.h`, `ip_local`). Nada de hilos ni de llamadas a Windows: los datos ya vienen en `red`.

## Prueba
`tests/prueba_pantallas_red.cpp`: «Conexión: *».
