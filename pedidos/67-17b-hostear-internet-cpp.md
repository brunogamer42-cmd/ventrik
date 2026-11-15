# 67-17b: el panel «Desde internet» del paso Conexión (src/client/ui/hostear_internet.cpp, nuevo)

Devolvé `src/client/ui/hostear_internet.cpp` entero. Es nuevo y define **solo** `dibujar_desde_internet`, ya declarada en `src/client/ui/hostear.h` (te lo paso de contexto). `ip_local` ya existe en otro archivo: usala, no la definas.

## Includes
`"client/ui/hostear.h"`, después `<string>`, y después `"client/ui/theme.h"`. Todo en `namespace ventrik::ui {`. Las ayudas van en un `namespace {` al principio.

## Ayudas
- `con_puerto(red::Direccion direccion, std::uint16_t puerto)`: `direccion.puerto = puerto; return red::a_texto(direccion);`
- `enum class Senal { bien, cuidado, mal, nada };` y `float fila(Senal senal, std::string_view texto, float x, float y, float ancho)`: a la izquierda, centrado en `(x + px(8), y + px(9))`: `bien` → `dibujar_icono(*ImGui::GetWindowDrawList(), Icono::verificado, centro, px(13), tono(color::verde))`; los otros → `AddCircleFilled(centro, px(4.5f), tono(c))` con `c` = `amarillo`, `rojo` o `apagado`. El texto con `escribir_envuelto(ImVec2(x + px(24), y), texto, color::texto2, ancho - px(24))`. Devuelve `y + alto_envuelto(texto, ancho - px(24)) + px(10)`.
- `bool casilla_viva(std::string_view etiqueta, ImVec2 donde, bool& valor, bool deja, std::string_view aviso)`: si `!deja`: `apagado(aviso, [&] { casilla(etiqueta, donde, false); }); return false;`. Si no: si `casilla(etiqueta, donde, valor)` → `valor = !valor; return true;`; si no `false`.

## `dibujar_desde_internet(idioma, red, cambio, caja, x, y, ancho)`
Textos con `texto(idioma, Clave::...)` (abreviá con una lambda `t`) y `con_datos`. Notas con `escribir_envuelto(donde, texto, color, ancho, medida::letra_chica)` y su alto con `alto_envuelto(texto, ancho, medida::letra_chica)`. `const std::string puerto = std::to_string(red.config.puerto);` `const bool hay_relay = !red.config.relays.empty();` `std::string ip = ip_local(red);` (si está vacía: `t(hostear_red_no_se_sabe)`).

1. **Caja oscura** desde `(x, y)`, adentro con `px(14)` de margen (`ix = x + px(14)`, `iancho = ancho - px(28)`):
   - `hostear_red_modem` en `color::texto`, `Letra::negrita`, `medida::letra`;
   - `px(26)` más abajo, tres pasos numerados `"1. "`, `"2. "`, `"3. "` + texto, con `escribir_envuelto(..., color::texto2, iancho)` y `px(6)` entre uno y otro: `con_datos(t(hostear_red_paso_1), {puerto, ip})`, `t(hostear_red_paso_2)`, `t(hostear_red_paso_3)`;
   - `px(8)` más abajo, la casilla `hostear_red_upnp` con `casilla_viva(..., red.config.upnp, !red.sin_upnp, t(hostear_red_upnp_viejo))`; si da `true` → `cambio.cambio = true`. Si `red.sin_upnp`, debajo (`px(28)`) la nota `hostear_red_upnp_viejo` en `color::amarillo`.
   - La caja termina `px(14)` debajo de lo último: `caja = std::make_pair(ImVec2(x, y), ImVec2(x + ancho, fin));` (no la dibujes: la dibuja quien llama).
2. `px(16)` debajo de la caja, tres `fila`s:
   - Firewall: `con_datos(t(hostear_red_firewall), {estado})`; `puestas` → `firewall_puestas`, `bien`; `faltan` → `firewall_faltan`, `cuidado`; `apagado` → `firewall_apagado`, `bien`; `no_se_sabe` → `firewall_no_se_sabe`, `nada`.
   - Red local: si `red.tipo == servidor::TipoDeRed::publica && !red.config.abrir_en_redes_publicas` o `ip_local(red)` vacía → `t(hostear_red_local_no)`, `cuidado`. Si no → `con_datos(t(hostear_red_local_responde), {ip + ":" + puerto})`, `bien`.
   - Desde internet: `con_datos(t(hostear_red_desde), {detalle})`. Sin `red.prueba` → `hostear_red_sin_probar`, `nada`. Con prueba, según `red.prueba->alcance` (`cliente::Alcance`): `responde` → `con_datos(t(hostear_red_responde), {publica})`, `bien`; `no_responde` → `con_datos(t(hostear_red_no_responde), {publica})`, `red.config.usar_relay ? cuidado : mal`; `misma_red` → `hostear_red_misma_red`, `cuidado`; `demasiadas` → `hostear_red_demasiadas`, `cuidado`; `sin_relay` → `hostear_red_sin_relay`, `cuidado`; `no_se_abrio` → `hostear_red_no_se_abrio`, `mal`; `sin_probar` → `hostear_red_sin_probar`, `nada`. `publica` = `con_puerto(*red.prueba->ip_publica, red.config.puerto)` si hay `ip_publica`, si no `t(hostear_red_no_se_sabe)`.
3. `px(4)` más abajo, el botón, con `ImGui::SetCursorScreenPos` y alto `px(36)`, ancho `ancho_boton(texto, Estilo::biselado)`, id `"##probar_internet"`: si `!hay_relay` → `apagado(t(hostear_red_sin_relays), ...)` con el botón `hostear_red_probar` adentro; si `red.probando` → el mismo con `hostear_red_probando` entre `ImGui::BeginDisabled()` y `ImGui::EndDisabled()`; si no → `if (boton(...)) cambio.probar = true;`. Si `!hay_relay`, `px(44)` debajo del botón la nota `hostear_red_sin_relays` en `color::amarillo`.
4. `px(12)` más abajo, la nota `hostear_red_cgnat` en `color::apagado`.
5. `px(14)` más abajo, la casilla `hostear_red_usar_relay` con `casilla_viva(..., red.config.usar_relay, hay_relay, t(hostear_red_sin_relays))`; si da `true`: `if (!red.config.usar_relay) red.config.ocultar_ip = false;` y `cambio.cambio = true`. `px(30)` más abajo, `hostear_red_ocultar_ip` con `casilla_viva(..., red.config.ocultar_ip, hay_relay && red.config.usar_relay, t(hostear_red_sin_relays))`; si da `true` → `cambio.cambio = true`.
6. Si `red.tipo == servidor::TipoDeRed::publica`: `px(36)` más abajo la nota `hostear_red_publica` en `color::amarillo` y debajo (`px(8)`) la casilla `hostear_red_abrir_publicas` con `casilla_viva(..., red.config.abrir_en_redes_publicas, true, {})`; si da `true` → `cambio.cambio = true`.
7. Devuelve la `y` del final (`px(26)` debajo de la última casilla).

## Reglas
Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete. Usá solo funciones que ya existen (`piezas.h`, `textos.h`, `red.h`, `ip_local`). Nada de hilos ni de llamadas a Windows: los datos ya vienen en `red`.

## Prueba
`tests/prueba_pantallas_red.cpp`: «Conexión: *».
