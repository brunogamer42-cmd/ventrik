# Pedido: dos líneas en programa.cpp (los caminos al reconectar y soltar la función del enlace)

Archivo: `src/client/ui/programa.cpp` (está entero en el contexto; es muy grande). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Son **exactamente dos líneas nuevas** y nada más: no cambies, ordenes, reformatees ni borres ninguna otra línea.

## Línea 1: al reconectar se conservan los caminos guardados

En `Programa`, en el bloque que copia lo guardado del mismo servidor a `pendiente_`:

```cpp
    if (const auto* guardado = cliente::buscar_guardado(guardados_, pendiente_.direccion);
        guardado != nullptr && guardado->huella == pendiente_.huella) {
      pendiente_.texto = guardado->texto;
      pendiente_.nombre_canal = guardado->nombre_canal;
      pendiente_.leidos = guardado->leidos;
      pendiente_.personas = guardado->personas;
      pendiente_.avisos = guardado->avisos;
      pendiente_.dia_de_bajadas = guardado->dia_de_bajadas;
      pendiente_.bajado_solo_hoy = guardado->bajado_solo_hoy;
    }
```

agregá, justo después de `pendiente_.bajado_solo_hoy = guardado->bajado_solo_hoy;` y antes de la `}`:

```cpp
      pendiente_.caminos = guardado->caminos;
```

(`cliente::ServidorGuardado` tiene el campo `protocolo::Caminos caminos;`; sin esta línea, el `cliente::recordar(guardados_, pendiente_)` de más abajo pisa los caminos guardados con unos vacíos.)

## Línea 2: soltar la función que guarda `this` cuando termina la ventana

Al final de `abrir_programa`, después de

```cpp
  const int salida = ventana.correr([&programa] { return programa.atender(); }, [&programa] { programa.cuadro(); });
```

agregá, en la línea siguiente (antes de `cliente::vaciar_temporales_de_comprimidos(temporales);`):

```cpp
  ventana.al_recibir_enlace({});
```

(`Ventana::al_recibir_enlace` recibe un `std::function<void(std::string)>`; con `{}` queda vacía y la ventana ya no puede llamar a `programa` después de que se destruya.)

## Qué no hacer

- Ninguna otra línea cambia: ni `al_terminar_la_sesion`, ni `antes_de_salir`, ni includes, ni nada del resto del archivo.
- No agregues comentarios.
