# 67-17c: el panel «Puerto y placa de red» del paso Conexión (src/client/ui/hostear_red.cpp)

Devolvé `src/client/ui/hostear_red.cpp` entero. Ya existe con `solo_ip` (en el `namespace {` del principio), `poner_red`, `ip_local` y `resumen_de_red`: todo eso queda igual, letra por letra. Agregá **solo** la definición de `dibujar_puerto_y_placa` (declarada en `src/client/ui/hostear.h`) al final, antes del cierre del namespace. Si hace falta, sumá `#include` de la biblioteca estándar. Corto: lo nuevo en menos de 120 líneas, sin líneas vacías de más y sin repetir cálculos.

## La función
- `dibujar_puerto_y_placa(idioma, red, configurando, cambio, x, y, ancho)`: dibuja desde `(x, y)` con ancho `ancho` y devuelve dónde termina (la `y` de abajo). Las etiquetas van con `escribir(donde, texto, color::apagado, Letra::normal, medida::letra_chica)`; las notas con `escribir_envuelto(donde, texto, color, ancho, medida::letra_chica)` y avanzan `alto_envuelto(texto, ancho, medida::letra_chica)`.
  1. Etiqueta `hostear_red_puerto` en `(x, y)`. En `(x, y + px(20))` (con `ImGui::SetCursorScreenPos`): `const bool listo = campo("##puerto_servidor", {}, red.puerto, ImVec2(ancho, px(38)), Icono::ninguno, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CharsDecimal, color::pozo);`
  2. El número escrito: `std::uint16_t numero = 0; const bool valido = servidor::leer_puerto(a_utf16(red.puerto.data()), numero) && numero >= 1024;`. Si `(listo || ImGui::IsItemDeactivatedAfterEdit()) && valido && numero != red.config.puerto`: `red.config.puerto = numero; red.puerto_ocupado = false; cambio.cambio = true;`.
  3. Nota en `(x, y + px(20) + px(38) + px(8))`: `!valido` → `hostear_red_puerto_malo` en `color::rojo`; si no, `red.puerto_ocupado` → `hostear_red_puerto_ocupado` en `color::rojo`; si no → `hostear_red_puerto_nota` en `color::apagado`. Si `configurando`, debajo otra nota `hostear_red_al_reiniciar` en `color::amarillo`.
  4. `px(14)` más abajo: etiqueta `hostear_placa`, y `px(18)` más abajo el desplegable `desplegable("##placa_servidor", donde, ancho, opciones, elegida)`. `opciones`: primero `texto(idioma, Clave::hostear_placa_valor)`, después una por placa: su `nombre`, y si tiene una IP `ipv4` con `para_invitar`, `", "` y `solo_ip` de la primera. `elegida`: 0 si `config.placa` está vacío, si no 1 + la posición de la placa con ese `id` (0 si no está). Si devuelve un número distinto de `elegida`: `config.placa` = `""` para el 0 o el `id` de esa placa; `cambio.cambio = true;`. Después, `px(38) + px(8)` más abajo, nota `hostear_red_placa_nota` en `color::apagado`.
  5. `px(18)` más abajo, una grilla de 2 x 2 (columna derecha en `x + (ancho + px(16)) / 2`; cada celda: etiqueta y, `px(18)` más abajo, el valor con `escribir(donde, valor, color::texto, Letra::negrita, medida::letra)`; filas a `px(46)` una de otra):
     - `hostear_red_ip_local`: `ip_local(red)`; si está vacía, `hostear_red_preguntando` si `red.placas.empty()` y `hostear_red_no_se_sabe` si no.
     - `hostear_red_ip_publica`: `solo_ip(*red.prueba->ip_publica)` si `red.prueba` tiene `ip_publica`; si no, `hostear_red_preguntando` si `red.probando` y `hostear_red_no_se_sabe` si no.
     - etiqueta `hostear_puerto`, valor `con_datos(texto(idioma, Clave::hostear_red_puerto_valor), {std::to_string(red.config.puerto)})`.
     - `hostear_red_descubrimiento`: `texto(idioma, Clave::hostear_red_descubrimiento_valor)`.
     Devuelve la `y` del final de la segunda fila (su valor) más `px(18)`.

## Reglas
Sin comentarios (tampoco `// namespace`). Sin memcpy/strcpy/sprintf/new/delete. Usá solo funciones que ya existen (las de `piezas.h`, `textos.h`, `utf.h`, `firewall.h`, `red.h`) y `solo_ip`. Nada de hilos ni de llamadas a Windows: los datos ya vienen en `red`.

## Prueba
`tests/prueba_pantallas_red.cpp`: «Conexión: el panel del puerto*».
