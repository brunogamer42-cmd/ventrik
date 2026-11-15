# 67-17b1: el panel «Desde internet», parte 1: las ayudas, la caja y las filas (src/client/ui/hostear_internet.cpp, nuevo)

Devolvé `src/client/ui/hostear_internet.cpp` entero. Es nuevo. `ip_local` ya existe en otro archivo: usala, no la definas. Corto: menos de 120 líneas, sin líneas vacías de más.

## Includes
`"client/ui/hostear.h"`, después `<array>`, `<string>`, `<utility>`, y después `"client/ui/theme.h"`. Todo en `namespace ventrik::ui {`. Las ayudas van en un `namespace {` al principio.

## Ayudas
- `con_puerto(red::Direccion direccion, std::uint16_t puerto)`: `direccion.puerto = puerto; return red::a_texto(direccion);`
- `enum class Senal { bien, cuidado, mal, nada };` y `float fila(Senal senal, std::string_view texto, float x, float y, float ancho)`: a la izquierda, centrado en `(x + px(8), y + px(9))`: `bien` → `dibujar_icono(*ImGui::GetWindowDrawList(), Icono::verificado, centro, px(13), tono(color::verde))`; los otros → `AddCircleFilled(centro, px(4.5f), tono(c))` con `c` = `amarillo`, `rojo` o `apagado`. El texto con `escribir_envuelto(ImVec2(x + px(24), y), texto, color::texto2, ancho - px(24))`. Devuelve `y + alto_envuelto(texto, ancho - px(24)) + px(10)`.
- `bool casilla_viva(std::string_view etiqueta, ImVec2 donde, bool& valor, bool deja, std::string_view aviso)`: si `!deja`: `apagado(aviso, [&] { casilla(etiqueta, donde, false); }); return false;`. Si no: si `casilla(etiqueta, donde, valor)` → `valor = !valor; return true;`; si no `false`.

- `float caja_y_filas(Idioma idioma, RedDelPaso& red, CambioDeRed& cambio, std::optional<std::pair<ImVec2, ImVec2>>& caja, float x, float y, float ancho)`: hace los pasos 1 y 2 de abajo y devuelve la `y` que queda debajo de la última fila.

## `dibujar_desde_internet(idioma, red, cambio, caja, x, y, ancho)` (declarada en `src/client/ui/hostear.h`)
Por ahora solo `return caja_y_filas(idioma, red, cambio, caja, x, y, ancho);`. El resto llega en otro pedido.

## `caja_y_filas`
Textos con `texto(idioma, Clave::...)` (abreviá con una lambda `t`) y `con_datos`. `const std::string puerto = std::to_string(red.config.puerto);` `std::string ip = ip_local(red);` (si está vacía: `t(Clave::hostear_red_no_se_sabe)`). Usá una sola variable `float yy = y;` que va bajando.

1. **Caja oscura** desde `(x, y)`, adentro con `px(14)` de margen (`ix = x + px(14)`, `iancho = ancho - px(28)`), empezando en `yy = y + px(14)`:
   - `escribir(ImVec2(ix, yy), t(Clave::hostear_red_modem), color::texto, Letra::negrita, medida::letra);` y `yy += px(26);`
   - los tres pasos en un solo `for` sobre `const std::array<std::string, 3> pasos = {"1. " + con_datos(t(Clave::hostear_red_paso_1), {puerto, ip}), "2. " + std::string(t(Clave::hostear_red_paso_2)), "3. " + std::string(t(Clave::hostear_red_paso_3))};`: cada uno `escribir_envuelto(ImVec2(ix, yy), paso, color::texto2, iancho);` y `yy += alto_envuelto(paso, iancho) + px(6);`
   - `yy += px(2);` y la casilla: `if (casilla_viva(t(Clave::hostear_red_upnp), ImVec2(ix, yy), red.config.upnp, !red.sin_upnp, t(Clave::hostear_red_upnp_viejo))) cambio.cambio = true;` y `yy += px(28);`
   - si `red.sin_upnp`: la nota `t(Clave::hostear_red_upnp_viejo)` con `escribir_envuelto(ImVec2(ix, yy), ..., color::amarillo, iancho, medida::letra_chica)` y `yy += alto_envuelto(..., iancho, medida::letra_chica);`
   - `yy += px(14); caja = std::make_pair(ImVec2(x, y), ImVec2(x + ancho, yy)); yy += px(16);` (la caja no la dibujes: la dibuja quien llama).
2. Tres `fila`s, con tablas y sin `switch`:
   - Firewall: `constexpr std::array<std::pair<Clave, Senal>, 4> kFirewall = {{{Clave::hostear_red_firewall_puestas, Senal::bien}, {Clave::hostear_red_firewall_faltan, Senal::cuidado}, {Clave::hostear_red_firewall_apagado, Senal::bien}, {Clave::hostear_red_firewall_no_se_sabe, Senal::nada}}};` (en el orden de `servidor::EstadoDelFirewall { puestas, faltan, apagado, no_se_sabe }`). `const auto& firewall = kFirewall[static_cast<std::size_t>(red.firewall)];` `yy = fila(firewall.second, con_datos(t(Clave::hostear_red_firewall), {t(firewall.first)}), x, yy, ancho);`
   - Red local: si `(red.tipo == servidor::TipoDeRed::publica && !red.config.abrir_en_redes_publicas) || ip_local(red).empty()` → `fila(Senal::cuidado, t(Clave::hostear_red_local_no), ...)`; si no → `fila(Senal::bien, con_datos(t(Clave::hostear_red_local_responde), {ip + ":" + puerto}), ...)`.
   - Desde internet: `constexpr std::array<std::pair<Clave, Senal>, 7> kAlcance = {{{Clave::hostear_red_sin_probar, Senal::nada}, {Clave::hostear_red_responde, Senal::bien}, {Clave::hostear_red_no_responde, Senal::mal}, {Clave::hostear_red_misma_red, Senal::cuidado}, {Clave::hostear_red_demasiadas, Senal::cuidado}, {Clave::hostear_red_sin_relay, Senal::cuidado}, {Clave::hostear_red_no_se_abrio, Senal::mal}}};` (en el orden de `cliente::Alcance { sin_probar, responde, no_responde, misma_red, demasiadas, sin_relay, no_se_abrio }`). `const cliente::Alcance alcance = red.prueba ? red.prueba->alcance : cliente::Alcance::sin_probar;` `const std::string publica = red.prueba && red.prueba->ip_publica ? con_puerto(*red.prueba->ip_publica, red.config.puerto) : std::string(t(Clave::hostear_red_no_se_sabe));` `Senal senal = kAlcance[static_cast<std::size_t>(alcance)].second;` y si `alcance == cliente::Alcance::no_responde && red.config.usar_relay` → `senal = Senal::cuidado`. `return fila(senal, con_datos(t(Clave::hostear_red_desde), {con_datos(t(kAlcance[static_cast<std::size_t>(alcance)].first), {publica})}), x, yy, ancho);`

Todas las claves están escritas acá con su nombre exacto: no inventes otras.

## Reglas
Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete. Usá solo funciones que ya existen (`piezas.h`, `textos.h`, `red.h`, `ip_local`). Nada de hilos ni de llamadas a Windows: los datos ya vienen en `red`.

## Prueba
`tests/prueba_pantallas_red.cpp`: «Conexión: la caja y las filas*».
