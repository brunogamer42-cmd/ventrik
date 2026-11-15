# 67-08b: la sección Red de Ajustes, parte 2 (agregar un relay) (src/client/ui/ajustes.cpp)

El archivo es grande: devolvé solo los bloques de cambios. Lo que no se nombra acá queda igual, letra por letra.

`PantallaAjustes` ya tiene (ajustes.h): `Campo enlace_relay`, `std::optional<protocolo::RelayConocido> relay_por_confirmar` y `std::string error_relay`. `src/client/lista_de_relays.h` ya existe:
```
enum class AgregarRelay { agregado, repetido, lleno };
std::optional<protocolo::RelayConocido> relay_de_enlace(std::string_view texto);
AgregarRelay agregar_relay(Guardados& guardados, const protocolo::RelayConocido& relay);
bool quitar_relay(Guardados& guardados, const cifrado::Huella::Bytes& huella);
```

`Dibujo::red(ImVec2 desde, float ancho)` ya existe. Los lugares a cambiar, copiados tal cual del archivo (cada línea aparece una sola vez):
```
                                                {Seccion::red, Clave::ajustes_red, Clave::ajustes_grupo_conexion, 6},
  void barra() {
  float red(ImVec2 desde, float ancho) {
    float y = titulo(desde, Clave::ajustes_red);
    y += px(10);
    y += px(24);
    const std::string_view buscar_local = t(Clave::ajustes_red_buscar_local);
    const float alto = y - desde.y;
```
En `red()`, el `y += px(10);` seguido de `y += px(24);` está justo antes de `const std::string_view buscar_local = ...`. Lo nuevo de la parte 2 va entre esas dos líneas. Usá como texto a BUSCAR solo líneas de esta lista o de las partes mostradas, copiadas exactas: nada de `alto_buscar` ni otras que no estén.

## Arreglo en `red()`: el panel tapa todo
Hoy `red()` llama a `panel(...)` al final, y como dibuja un rectángulo lleno encima, tapa todo lo de la sección. Se arregla con canales, igual que `seccion()` de `hostear.cpp`:
- justo después de `float red(ImVec2 desde, float ancho) {`: `ImDrawList& dibujo = *ImGui::GetWindowDrawList();`, `dibujo.ChannelsSplit(2);` y `dibujo.ChannelsSetCurrent(1);`;
- después de `const float alto = y - desde.y;`: `dibujo.ChannelsSetCurrent(0);`, el `panel(...)` que ya está, y `dibujo.ChannelsMerge();` antes del `return`.

## Cambio en `kMenu`
0. La fila `{Seccion::red, Clave::ajustes_red, Clave::ajustes_grupo_conexion, 6}` pasa a terminar en `0` en vez de `6` (deja de tener PRONTO). Es el único cambio fuera de la clase.

## Cambios en la clase `Dibujo`
1. `barra()`: si hay `pantalla_.relay_por_confirmar` y se apretó Escape (`ImGui::IsKeyPressed(ImGuiKey_Escape, false)`), se hace `pantalla_.relay_por_confirmar.reset()` y **no** se vuelve (`pedido_.volver` queda falso en ese cuadro). Si `pedido_.volver` queda verdadero, borrar `relay_por_confirmar`, `error_relay` y el campo (`poner(pantalla_.enlace_relay, "")`).
2. En `red()`, en el lugar dicho:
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

## Reglas
Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete. Textos solo con `Clave::` (ya existen en lang/). Nada se anima. No cambies otras secciones ni otras funciones.

## Prueba
`tests/prueba_pantallas_red.cpp`: «Ajustes → Red: un enlace…» (las dos primeras de Red).
