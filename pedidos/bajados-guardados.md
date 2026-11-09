# Pedido: programa.dat versión 11 recuerda los archivos bajados

Archivo: `src/client/guardados.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. `guardados.h` (en el contexto) ya declara `BajadaRecordada`, `Guardados::bajadas`, `kMaximoBajadasRecordadas` (256), `kMaximoArchivoGuardados` (655360) y las cuatro funciones de abajo.

## Por qué

Ventrik se olvida de los archivos que bajó al cerrarse o reconectarse. Desde ahora `programa.dat` guarda, por cada archivo bajado, el servidor (dirección y huella del servidor), el número del archivo, su tamaño, su huella SHA-256 y la ruta en la PC (UTF-8). Es un archivo que lee datos del disco: cada largo se valida antes de usarlo y lo raro se rechaza como dañado, igual que el resto del archivo.

## Cambio 1: versión y tope

- `kVersion` pasa de `10` a `11`, y agregá `constexpr std::uint16_t kVersionConBajadas = 11;` debajo de `kVersionConArchivos`.
- Debajo de `kAMedias`, agregá

```cpp
constexpr std::size_t kBajada =
    6 + kHuella + protocolo::kBytesIdArchivo + 8 + protocolo::kBytesHuellaArchivo + 2 + kMaximoBytesRuta;
```

  y sumale al final del `static_assert` de `kMaximoArchivoGuardados` (dentro de la misma expresión, después de `(kMaximoSubidasAMedias + kMaximoBajadasAMedias) * kAMedias`) el término `+ 2 + kMaximoBajadasRecordadas * kBajada`.

## Cambio 2: validar (en el namespace sin nombre)

- `bool son_validas(const std::vector<BajadaRecordada>& bajadas)`: `true` si hay como mucho `kMaximoBajadasRecordadas`, todas cumplen `es_valida` y no hay dos con el mismo `servidor` (dirección) y el mismo `archivo`.
- En `son_validos(const Guardados&)`, sumá `&& son_validas(guardados.bajadas)` junto a `son_validas(guardados.a_medias)`.

`es_valida(const BajadaRecordada&)` (fuera del namespace sin nombre, junto a `es_valida(const TransferenciaGuardada&)`) es `true` solo si: `servidor.ipv4 != 0`, `servidor.puerto != 0`, `huella_servidor != cifrado::Huella::Bytes{}`, `archivo != protocolo::IdArchivo{}`, `huella != protocolo::HuellaArchivo{}`, `protocolo::es_tamano_de_archivo_valido(tamano)`, `!ruta.empty()`, `ruta.size() <= kMaximoBytesRuta` y `es_utf8_valido(ruta)`.

## Cambio 3: leer y escribir (en el namespace sin nombre, después de `escribir_a_medias`)

Formato, en este orden: cantidad `u16`; por cada una: `ipv4` `u32`, `puerto` `u16`, `huella_servidor` (`kHuella` bytes), `archivo` (`protocolo::kBytesIdArchivo` bytes), `tamano` `u64`, `huella` (`protocolo::kBytesHuellaArchivo` bytes), `ruta` como texto con tope `kMaximoBytesRuta`.

- `bool leer_bajadas(protocolo::Lector& lector, std::vector<BajadaRecordada>& bajadas)`: lee la cantidad; si es mayor que `kMaximoBajadasRecordadas` devuelve `false` sin leer más. Si no, lee cada una mientras `lector.ok()`, copiando los bytes fijos solo si `lector.ok()` (igual que `leer_a_medias`). Devuelve `lector.ok()`.
- `void escribir_bajadas(protocolo::Escritor& escritor, const std::vector<BajadaRecordada>& bajadas)`: escribe lo mismo, en el mismo orden.
- En `leer_guardados`, justo después del bloque de `leer_a_medias` (antes del `if (version == 0 || ...`), agregá

```cpp
  if (version >= kVersionConBajadas && !leer_bajadas(lector, leidos.bajadas)) {
    return LecturaGuardados::danados;
  }
```

- En `armar_guardados`, después de `escribir_a_medias(escritor, guardados.a_medias);`: `escribir_bajadas(escritor, guardados.bajadas);`.

Un archivo de la versión 10 o anterior se lee con `bajadas` vacío.

## Cambio 4: las funciones públicas (después de `poner_a_medias`)

- `bajada_de(guardados, servidor, archivo)`: puntero a la primera de `guardados.bajadas` con `una.servidor == servidor.direccion`, `conoce_huella(servidor, una.huella_servidor)` y `una.archivo == archivo`; si no hay, `nullptr`.
- `recordar_bajada(guardados, servidor, bajada)`: pone `bajada.servidor = servidor.direccion` y `bajada.huella_servidor = servidor.huella`. Si `!es_valida(bajada)`, devuelve `false` sin tocar nada. Si ya hay una con la misma dirección y el mismo `archivo`: si además coinciden `huella_servidor`, `tamano`, `huella` y `ruta`, devuelve `false` sin tocar nada; si no, la borra. Después agrega `bajada` al final; mientras haya más de `kMaximoBajadasRecordadas`, borra la primera (la más vieja). Devuelve `true`.
- `olvidar_bajada(guardados, servidor, archivo)`: borra todas las que tengan `una.servidor == servidor.direccion` y ese `archivo` (sin mirar la huella del servidor). Devuelve `true` si borró alguna.

Usá `std::find_if` / `std::remove_if` como el resto del archivo.

## Qué no hacer

- No cambies el formato de nada de lo que ya existe ni el orden en que se escribe: lo nuevo va al final.
- No cambies `guardados.h`.
- Sin comentarios, sin `memcpy`/`strcpy`/`sprintf`/`new`/`delete`, sin tabulaciones.

## Prueba

- `tests/prueba_bajadas_guardadas.cpp` (nuevo): ida y vuelta de la versión 11, lectura de la 10 sin bajadas, topes, validaciones, reemplazo, la más vieja que se olvida, otro servidor en la misma dirección, y una cantidad mayor que 256 en el archivo, que se lee como dañado.
- `tests/prueba_guardados.cpp`: las de siempre, con la versión actual en 11 (las pruebas que miran el byte de la versión y las que recortan la cola del archivo ya están ajustadas).
