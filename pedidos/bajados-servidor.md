# Pedido: tarjetas y avisos de los archivos ya bajados (servidor.cpp)

Archivo: `src/client/ui/servidor.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Son cinco cambios chicos, todos en funciones que ya existen. `servidor.h` (en el contexto) ya tiene `kTopeComprobados`, `PantallaServidor::recordados`, `PantallaServidor::comprobados`, `por_abrir_sin_huella`, `por_abrir_cambio`, `Tarjeta::sin_huella`, `PedidoServidor::abrir_sin_huella` y `PedidoServidor::comprobar`; `motor_de_archivos.h` ya tiene `Fase::comprobando`, `Falla::cambio_en_la_carpeta`, `Falla::no_esta_en_la_carpeta` y `VistaDeArchivo::sin_huella`. Los textos nuevos ya están en `Clave`: `tarjeta_comprobando`, `tarjeta_cambio`, `tarjeta_no_esta_en_la_carpeta`, `tarjeta_sin_huella`, `archivo_cambio_titulo`, `archivo_cambio_texto`, `archivo_sin_huella_titulo`, `archivo_sin_huella_texto`; para el botón único se usa `Clave::seguridad_entendido` ("Entendido"), que ya existe.

## Por qué

Ventrik recuerda los archivos que bajó. Al volver a entrar, la pantalla pide comprobar la huella SHA-256 de cada archivo del chat que no tiene vista del motor, y el programa le pasa en `pantalla_.recordados` las vistas de lo ya bajado: "Comprobando el archivo…", descargado (solo si la huella coincide), descargado "solo por nombre y tamaño" (si no se pudo leer), o un aviso si cambió o ya no está en la carpeta. Antes de abrir, el programa comprueba otra vez; si cambió, muestra el aviso "Este archivo cambió" con un solo botón.

## Cambio 1: vista_de

Hoy devuelve la primera de `pantalla_.archivos` con ese `archivo`. Ahora:

1. `motor` = la **última** de `pantalla_.archivos` con ese `archivo` (o `nullptr`).
2. Si `motor != nullptr` y (`motor->subida` o `motor->fase != cliente::Fase::lista`), devolvé `motor` (lo que está pasando ahora manda).
3. Si no, la primera de `pantalla_.recordados` con ese `archivo`, si hay.
4. Si no, `motor`.

## Cambio 2: pedir la comprobación desde la tarjeta

En el lugar donde se dibuja la tarjeta de un mensaje con adjunto (justo después de `const cliente::VistaDeArchivo* vista = vista_de(guardado.adjunto->id);`), agregá: si `vista == nullptr`, la marca del adjunto (`protocolo::marca_para_mostrar(guardado.adjunto->marca)`) cumple `protocolo::esta_publicado(marca)` o es `EstadoArchivo::ya_no_esta` o `EstadoArchivo::por_borrar`, y `pantalla_.comprobados` no tiene `guardado.adjunto->id`: si `pantalla_.comprobados.size() >= kTopeComprobados`, vaciala; después insertá el id y hacé `pedido_.comprobar.push_back(*guardado.adjunto)`. Así se pide una sola vez por archivo y solo para las tarjetas que se ven (los mensajes fuera de la vista no se dibujan). Un archivo bloqueado por el antivirus nunca se pide.

## Cambio 3: tarjeta_de

En la rama de un adjunto con vista que no es subida (el `switch (vista->fase)` que tiene `en_cola`, `preparando`, `pasando`, `lista`, `fallo` y `default`):

- Nuevo caso `cliente::Fase::comprobando`: `poner(Clave::tarjeta_comprobando, Boton::ninguno);`.
- En `cliente::Fase::lista`, después del bloque de `vista->sin_marca`, agregá: si `vista->sin_huella`, `t.detalle = con_datos(texto(idioma, Clave::tarjeta_sin_huella), {t.detalle});`, `t.color = color::amarillo;` y `t.sin_huella = true;`.
- En `cliente::Fase::fallo`, en la rama que hoy pone `t.color = color::rojo;`: el color es `color::amarillo` si `vista->falla == cliente::Falla::cambio_en_la_carpeta`, `color::apagado` si es `cliente::Falla::no_esta_en_la_carpeta`, y `color::rojo` en lo demás (el botón sigue siendo `Boton::descargar`).
- En la lambda `de_falla`, dos casos nuevos antes del `default`: `cambio_en_la_carpeta` → `Clave::tarjeta_cambio`, `no_esta_en_la_carpeta` → `Clave::tarjeta_no_esta_en_la_carpeta` (como los otros: `std::string(texto(idioma, ...))`).

## Cambio 4: tocar el nombre en la tarjeta

En `tarjeta(...)`, donde hoy está

```cpp
      const bool peligroso = tocado && cliente::es_peligroso_en_windows(datos.ruta);
      if (tocado && (peligroso || datos.sin_marca)) {
        pantalla_.por_abrir = datos.ruta;
        pantalla_.por_abrir_sin_marca = !peligroso;
      } else if (tocado) {
```

el `if` pasa a ser `if (tocado && (peligroso || datos.sin_marca || datos.sin_huella))` y adentro queda:

```cpp
        pantalla_.por_abrir = datos.ruta;
        pantalla_.por_abrir_sin_huella = datos.sin_huella;
        pantalla_.por_abrir_sin_marca = !peligroso && !datos.sin_huella;
        pantalla_.por_abrir_cambio = false;
```

## Cambio 5: el aviso de abrir (peligroso)

- El título y el texto se eligen así (los dos con el mismo orden): si `pantalla_.por_abrir_cambio`, `archivo_cambio_titulo` / `archivo_cambio_texto`; si no, si `pantalla_.por_abrir_sin_huella`, `archivo_sin_huella_titulo` / `archivo_sin_huella_texto`; si no, como hoy (`sin_marca` o `peligroso`). El texto sigue llevando `{nombre_de_ruta(pantalla_.por_abrir)}`.
- Si `pantalla_.por_abrir_cambio`: en lugar de los dos botones hay uno solo, `boton("##cambio_entendido", t(Clave::seguridad_entendido), Estilo::principal, ...)`, del ancho de su texto, alineado a la derecha igual que hoy "Cancelar" (`desde.x + ancho - px(20) - su_ancho`, a la altura `pie`). Ese botón o `Escape` cierran el aviso. **Nunca** pone `pedido_.abrir`.
- Si no: los dos botones de hoy. Al tocar "Abrir igual": `pedido_.abrir = pantalla_.por_abrir;` y además `pedido_.abrir_sin_huella = pantalla_.por_abrir_sin_huella;`.
- Al cerrar (por cualquiera de los botones o `Escape`, en las dos variantes): `cerrar_ventana_emergente()`, `pantalla_.por_abrir.clear()` y los tres en `false`: `por_abrir_sin_marca`, `por_abrir_sin_huella`, `por_abrir_cambio`.

## Qué no hacer

- No cambies nada más: ni medidas, ni colores de lo que ya existe, ni otras pantallas.
- No animes nada.
- Sin comentarios, sin `memcpy`/`strcpy`/`sprintf`/`new`/`delete`, sin tabulaciones.

## Prueba

En `tests/prueba_pantallas.cpp`: "Un archivo ya bajado se pide comprobar una sola vez…" (textos y colores de los estados nuevos, un solo pedido por archivo, ninguno si está bloqueado, la tarjeta sale de lo recordado, lo del motor en curso manda, y entre dos del motor manda la última) y "Si un archivo ya bajado cambió o no se pudo comprobar…" (el aviso de cambio tiene un solo botón que cierra y nunca abre, Escape lo cierra, el de "no se pudo comprobar" pasa la aceptación con "Abrir igual" y abrir sin aviso no la pasa). Y todas las de tarjetas que ya estaban.
