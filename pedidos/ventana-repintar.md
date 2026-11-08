# Pedido: la ventana se repinta entera aunque WM_PAINT llegue fuera de su bucle

Archivo: `src/client/ui/ventana.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Son tres cambios chicos y nada más.

## Por qué

Ventrik dibuja solo cuando hace falta. Cuando Windows le pide repintar (`WM_PAINT`), hoy se entera únicamente si ese mensaje pasa por su propio bucle (`Ventana::correr`, la línea `presentar_igual_ = presentar_igual_ || (propio && mensaje.message == WM_PAINT);`). Pero `WM_PAINT` también llega por otros caminos: el bucle modal de un cartel de Windows (en XP, el aviso de seguridad al abrir un programa bajado), de mover la ventana, o un `RedrawWindow(..., RDW_UPDATENOW)`. Ahí va directo a `Ventana::procesar` y Ventrik no vuelve a presentar: en XP (sin el compositor de Windows) la zona que tapaba la otra ventana queda sin dibujar hasta que algo la redibuja por partes. Medido: después de un `RedrawWindow` con `RDW_UPDATENOW` la ventana presenta 0 cuadros.

## Cambio 1: procesar se entera de todo WM_PAINT

En `Ventana::procesar`, dentro del `switch (mensaje)`, agregá este caso (por ejemplo justo antes de `case WM_SIZE:`):

```cpp
    case WM_PAINT:
      if (yo != nullptr) {
        yo->presentar_igual_ = true;
      }
      break;
```

Tiene que terminar en `break` (no en `return`): después sigue a `DefWindowProcW` como hoy, que es quien valida la zona.

## Cambio 2: sacar la marca del bucle, que ahora sobra

En `Ventana::correr`, borrá la línea

```cpp
      presentar_igual_ = presentar_igual_ || (propio && mensaje.message == WM_PAINT);
```

(`DispatchMessageW` llama a `procesar`, que ahora la pone). No cambies nada más de ese `while`; `propio` se sigue usando abajo.

## Cambio 3: al volver al bucle, presentar si quedó pendiente

En `Ventana::correr`, justo después de

```cpp
    if (atender()) {
      pendientes = std::max(pendientes, 1);
    }
```

agregá:

```cpp
    if (presentar_igual_ && !perdido_) {
      pendientes = std::max(pendientes, 1);
    }
```

Así, cuando el control vuelve al bucle después de un cartel o de un `RedrawWindow`, se dibuja un cuadro entero enseguida (el cuadro con `presentar_igual_` borra todo y presenta la pantalla entera). Con `!perdido_` no se reintenta sin parar mientras Direct3D está perdido (eso ya lo maneja la espera de `perdido_`). Si la ventana no dibuja (minimizada, tapada, etc.) no pasa nada: `pendientes` solo se usa si `dibuja`.

## Qué no hacer

- No cambies `dibujar_cuadro`, `pide_cuadros`, el borrado de fondo ni ningún otro mensaje.
- No agregues miembros ni cambies `ventana.h`.
- Sin comentarios, sin `memcpy`/`strcpy`/`sprintf`/`new`/`delete`, sin tabulaciones.

## Prueba

`tests/prueba_ventana_repintar.cpp` (en el contexto): crea una `Ventana`, espera a que quede quieta, llama a `RedrawWindow(..., RDW_INVALIDATE | RDW_UPDATENOW)` desde `atender` y exige que después se presente al menos un cuadro entero (`UsoVentana::pixeles` ≥ el área de la ventana). Hoy presenta 0.
