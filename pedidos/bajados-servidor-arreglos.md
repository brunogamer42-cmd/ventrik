# Pedido: servidor.cpp, el aviso de un archivo sin comprobar no pierde el de "es un programa"

Archivo: `src/client/ui/servidor.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Son dos cambios chicos. En `Clave` ya están `archivo_confiar` ("Abrilo solo si confiás en quien lo mandó.") y el texto nuevo de `archivo_sin_huella_texto`, que ya no trae esa frase al final.

## Por qué

Un revisor de seguridad vio que un `.exe` cuya huella no se pudo comprobar mostraba solo "No se pudo comprobar el archivo" y perdía el aviso de "puede hacer cambios en tu PC", justo en la combinación más riesgosa. Lo mismo con un archivo sin la marca de internet.

## Cambio 1: tocar el nombre en la tarjeta

En `tarjeta(...)`, dentro del `if (tocado && (peligroso || datos.sin_marca || datos.sin_huella))`, la línea

```cpp
        pantalla_.por_abrir_sin_marca = !peligroso && !datos.sin_huella;
```

pasa a ser

```cpp
        pantalla_.por_abrir_sin_marca = !peligroso && datos.sin_marca;
```

## Cambio 2: el texto del aviso (peligroso)

Hoy `cuerpo` es `con_datos(t(clave_texto), {nombre})`. Ahora, con `nombre = cliente::nombre_de_ruta(pantalla_.por_abrir)`:

- Si `pantalla_.por_abrir_cambio`: `con_datos(t(Clave::archivo_cambio_texto), {nombre})`, como hoy.
- Si no, si `pantalla_.por_abrir_sin_huella`: `con_datos(t(Clave::archivo_sin_huella_texto), {nombre})`, un espacio y después:
  - si `cliente::es_peligroso_en_windows(pantalla_.por_abrir)`: `con_datos(t(Clave::archivo_peligroso_texto), {nombre})`;
  - si no, si `pantalla_.por_abrir_sin_marca`: `con_datos(t(Clave::archivo_sin_marca_texto), {nombre})`;
  - si no: `std::string(t(Clave::archivo_confiar))`.
- Si no, como hoy (`archivo_sin_marca_texto` si `por_abrir_sin_marca`, si no `archivo_peligroso_texto`).

El título no cambia (`clave_titulo` como está). Si la variable `clave_texto` deja de usarse, sacala.

## Qué no hacer

- No cambies nada más: ni los botones, ni las medidas, ni otras funciones.
- Sin comentarios, sin `memcpy`/`strcpy`/`sprintf`/`new`/`delete`, sin tabulaciones.

## Prueba

En `tests/prueba_pantallas.cpp`, "Si un archivo ya bajado cambió o no se pudo comprobar…" ahora también exige que una tarjeta sin huella y sin marca deje `por_abrir_sin_marca` en `true`. Y todas las de tarjetas que ya estaban.
