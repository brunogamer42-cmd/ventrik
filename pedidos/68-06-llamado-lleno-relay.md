# Pedido: un puente que encontró al servidor lleno se corta sin contar como fallo (src/relay/relay_puentes.cpp)

Archivo: `src/relay/relay_puentes.cpp` (está entero en el contexto). Devolvelo entero. `Puentes::revisar_saludo` ya puede devolver `Llamado::lleno` (el servidor existe pero no tiene lugar, o se le terminó la cuota).

## Por qué

Hoy todo lo que no es `avisar_al_servidor` se corta con `proteccion_.fallo(puente.ip, ahora)`, y a los 5 fallos la IP queda bloqueada 5 minutos. Un atacante que llena los lugares a medias de un servidor hace bloquear a la gente de verdad que reintenta.

## Qué cambiar, y nada más

En el bloque de `EtapaPuente::saludando`, después de

```cpp
      } else if (llamado == Llamado::cortar) {
        puente.cortar = true;
        registro_.avisar(EventoRelay::puente_sin_servidor, puente.ip, ahora);
        proteccion_.fallo(puente.ip, ahora);
      }
```

agregá una rama para `Llamado::lleno` que corte el puente y lo anote en el registro con `EventoRelay::sobre_el_tope`, **sin** llamar a `proteccion_.fallo`:

```cpp
      } else if (llamado == Llamado::lleno) {
        puente.cortar = true;
        registro_.avisar(EventoRelay::sobre_el_tope, puente.ip, ahora);
      }
```

(queda como un `else if` más de la misma cadena).

## Qué no hacer

- No cambies la rama de `Llamado::cortar` ni nada fuera de ese bloque. Sin comentarios.
