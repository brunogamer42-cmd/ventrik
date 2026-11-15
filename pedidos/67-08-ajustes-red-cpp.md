# 67-08: la sección Red de Ajustes (src/client/ui/ajustes.cpp)

Devolvé `src/client/ui/ajustes.cpp` entero. Lo que no se nombra acá queda igual, letra por letra.

`PantallaAjustes` ya tiene (ajustes.h): `Campo enlace_relay`, `std::optional<protocolo::RelayConocido> relay_por_confirmar` y `std::string error_relay`. `src/client/lista_de_relays.h` ya existe:
```
enum class AgregarRelay { agregado, repetido, lleno };
std::optional<protocolo::RelayConocido> relay_de_enlace(std::string_view texto);
AgregarRelay agregar_relay(Guardados& guardados, const protocolo::RelayConocido& relay);
bool quitar_relay(Guardados& guardados, const cifrado::Huella::Bytes& huella);
```

## Cambios fuera de la clase
1. Includes: `"client/lista_de_relays.h"`, `"common/cifrado/huella.h"` y `"common/red/red.h"` (orden alfabético con los demás).
2. `kMenu`: la fila de `Seccion::red` pasa de etapa `6` a `0` (deja de tener PRONTO).
3. `kBuscables`: el tamaño pasa de 42 a 45 y se agregan al final, después de los de descargas:
   `{Seccion::red, Clave::ajustes_red_usar_relay}`, `{Seccion::red, Clave::ajustes_red_relays}`, `{Seccion::red, Clave::ajustes_red_buscar_local}`.

## Cambios en la clase `Dibujo`
4. `contenido()`: agregar `case Seccion::red: fin = red(ImVec2(x, y), ancho); break;` junto a los demás.
5. `barra()`: si hay `pantalla_.relay_por_confirmar` y se apretó Escape (`ImGui::IsKeyPressed(ImGuiKey_Escape, false)`), se hace `pantalla_.relay_por_confirmar.reset()` y **no** se vuelve (`pedido_.volver` queda falso en ese cuadro). Si `pedido_.volver` queda verdadero, borrar `relay_por_confirmar`, `error_relay` y el campo (`poner(pantalla_.enlace_relay, "")`).
6. Método nuevo `float red(ImVec2 desde, float ancho)`, después de `descargas()`, con el mismo molde (calcula `alto` antes de `panel(...)` sumando exactamente los mismos saltos que usa al dibujar, y devuelve `desde.y + alto`):
   - `x = desde.x + px(kRelleno)`, `interior = ancho - 2 * px(kRelleno)`, `const auto& relays = actuales().relays;`.
   - `float y = titulo(desde, Clave::ajustes_red);`
   - Casilla `t(Clave::ajustes_red_usar_relay)` en `(x, y)` con `valor(Ajuste::usar_relay, cliente::kUsarRelayDeFabrica) != 0`; si se toca, `fijar(Ajuste::usar_relay, prendida ? 0 : 1)`. `y += px(46)`.
   - `etiqueta(ImVec2(x, y), Clave::ajustes_red_relays)`; `y += px(22)`; `nota(ImVec2(x, y), interior, Clave::ajustes_red_relays_nota)`; `y += alto_envuelto(nota) + px(12)`.
   - Lista: si está vacía, `nota(..., Clave::ajustes_red_sin_relays)` y `y += px(28)`. Si no, una fila de `px(52)` por relay, con `ImGui::PushID(i)`/`PopID()`:
     - arriba, en `y + px(6)`, con `escribir_cortado(..., ancho_texto, ..., color::texto, Letra::fuerte)`: el `nombre`, o si está vacío `red::a_texto(relay.camino.direccion)`;
     - abajo, en `y + px(28)`, en `color::apagado`, `Letra::normal`, `medida::letra_chica`: `con_datos(t(Clave::explorar_huella), {cifrado::Huella(relay.huella).a_texto()})`, cortado al mismo `ancho_texto`;
     - a la derecha, `boton("##quitar_relay", t(Clave::ajustes_red_quitar), Estilo::contorneado, ImVec2(ancho_quitar, px(34)))` en `(x + interior - ancho_quitar, y + px(9))`, con `ancho_quitar = ancho_boton(t(Clave::ajustes_red_quitar), Estilo::contorneado)` y `ancho_texto = interior - ancho_quitar - px(12)`. Si se toca: `cliente::quitar_relay(cambiar(), huella)` (copiá la huella antes, porque `cambiar()` puede copiar la lista) y cortá el bucle (`break`) después de cerrar el `PopID`.
     - `y += px(52)` por fila.
   - `y += px(10)`.
   - Si **no** hay `relay_por_confirmar`:
     - `ancho_agregar = ancho_boton(t(Clave::ajustes_red_agregar), Estilo::principal)`; el campo en `(x, y)`: `campo("##enlace_relay", t(Clave::ajustes_red_pegar), pantalla_.enlace_relay, ImVec2(interior - ancho_agregar - px(8), px(38)), Icono::ninguno, 0, color::pozo)`; el botón `boton("##agregar_relay", t(Clave::ajustes_red_agregar), Estilo::principal, ImVec2(ancho_agregar, px(38)))` en `(x + interior - ancho_agregar, y)`.
     - Al tocar Agregar: `const auto relay = cliente::relay_de_enlace(pantalla_.enlace_relay.data());`
       - sin relay → `error_relay = s(Clave::ajustes_red_enlace_roto)`;
       - si ya hay uno en `actuales().relays` con la misma huella → `error_relay = s(Clave::ajustes_red_repetido)`;
       - si `actuales().relays.size() >= protocolo::kMaximoRelays` → `error_relay = con_datos(t(Clave::ajustes_red_lleno), {std::to_string(protocolo::kMaximoRelays)})`;
       - si no → `error_relay.clear()` y `pantalla_.relay_por_confirmar = *relay` (todavía **no** se guarda nada).
     - `y += px(38)`. Si `error_relay` no está vacío: `escribir_cortado(ImVec2(x, y + px(6)), interior, pantalla_.error_relay, color::rojo, Letra::normal, medida::letra_chica)` y `y += px(24)`.
   - Si **hay** `relay_por_confirmar` (`const protocolo::RelayConocido nuevo = *pantalla_.relay_por_confirmar;`, copia):
     - `escribir_cortado(ImVec2(x, y), interior, t(Clave::ajustes_red_confirmar_titulo), color::naranja, Letra::fuerte, medida::letra_tarjeta)`; `y += px(28)`;
     - `escribir_envuelto(ImVec2(x, y), t(Clave::ajustes_red_confirmar_ayuda), color::texto2, interior, medida::letra_chica)`; `y += alto_envuelto(esa ayuda, interior, medida::letra_chica) + px(12)`;
     - nombre o dirección como en la lista (`color::texto`, `Letra::fuerte`), `y += px(24)`;
     - `const std::string huella = con_datos(t(Clave::explorar_huella), {cifrado::Huella(nuevo.huella).a_texto()});` entera con `escribir_envuelto(ImVec2(x, y), huella, color::texto, interior, medida::letra)`; `y += alto_envuelto(huella, interior, medida::letra) + px(16)`;
     - `boton("##confirmar_relay", t(Clave::ajustes_red_agregar), Estilo::principal, ImVec2(ancho_si, px(medida::alto_principal)))` en `(x, y)` y, a su derecha (`x + ancho_si + px(10)`), `boton("##cancelar_relay", t(Clave::explorar_cancelar), Estilo::contorneado, ...)`. Agregar: `cliente::agregar_relay(cambiar(), nuevo)`, después `relay_por_confirmar.reset()`, `error_relay.clear()` y `poner(pantalla_.enlace_relay, "")`. Cancelar: solo `relay_por_confirmar.reset()`.
     - `y += px(medida::alto_principal)`.
   - `y += px(24)`; casilla `t(Clave::ajustes_red_buscar_local)` en `(x, y)` con `valor(Ajuste::buscar_red_local_al_abrir, cliente::kBuscarRedLocalDeFabrica) != 0`, que alterna con `fijar` igual que la otra; `y += px(46)`.
   - Directorios, sin controles: `etiqueta(ImVec2(x, y), Clave::ajustes_red_directorios)`; el chip `t(Clave::servidor_chip_pronto)` con `chip(ImVec2(x + medir(t(Clave::ajustes_red_directorios), Letra::normal, medida::letra_chica).x + px(10), y - px(2)), ...)`; `y += px(24)`; `escribir(ImVec2(x, y), con_datos(t(Clave::ajustes_llega_en), {"7"}), color::texto2, Letra::normal, medida::letra_chica)`; `y += px(30)`.
   - El `alto` es `y - desde.y` del final con todos esos saltos, calculado **antes** de `panel()` (como `descargas()`: primero los altos de los textos envueltos, después la suma).

## Reglas
Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete. Textos solo con `Clave::` (ya existen en lang/). Nada se anima. No cambies otras secciones ni otras funciones.

## Prueba
`tests/prueba_pantallas_red.cpp`: «Ajustes → Red*». Y en `tests/prueba_pantallas.cpp`, «En Ajustes*» tienen que seguir pasando.
