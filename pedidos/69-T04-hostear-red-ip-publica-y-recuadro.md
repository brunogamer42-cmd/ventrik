# Pedido 69-T04: «IP pública» solo si es pública, y el recuadro «Puerto y placa de red» no corta los valores

Archivo a devolver entero: `src/client/ui/hostear_red.cpp`. Dos cambios, nada más.

## Cambio 1: función nueva `ip_publica_para_mostrar`
Agregar, fuera del namespace anónimo y dentro de `namespace ventrik::ui`, antes de `dibujar_puerto_y_placa`:

`std::string ip_publica_para_mostrar(Idioma idioma, const RedDelPaso& red)`

- Si `red.prueba && red.prueba->ip_publica`: copiar la dirección, ponerle `puerto = 65535` y, si `protocolo::es_direccion_aceptable(copia, protocolo::ReglasDeEnlace{})` da true, devolver `solo_ip(*red.prueba->ip_publica)`. Si da false (privada, 127.x, enlace local, CGNAT 100.64/10), devolver `std::string(texto(idioma, Clave::hostear_red_no_se_sabe))`.
- Si no hay prueba o no hay ip_publica: `red.probando` devuelve `texto(idioma, Clave::hostear_red_preguntando)`, y si no, `texto(idioma, Clave::hostear_red_no_se_sabe)` (igual que el bloque de hoy).
- Reemplazar el bloque actual de `ip_publica_valor` (el `std::string ip_publica_valor;` con sus if/else, líneas 140-147) por `const std::string ip_publica_valor = ip_publica_para_mostrar(idioma, red);`.
- Agregar `#include "common/protocol/caminos.h"` si hace falta. La función se declara en `hostear.h` en un pedido aparte: no tocar `hostear.h`.

## Cambio 2: alto del recuadro
La última línea de `dibujar_puerto_y_placa`, `return y_actual + px(46) + px(18);`, es el borde de arriba de los valores de la última fila. Debe devolver el borde de abajo, sumando el alto del valor en negrita, que es `px(medida::letra)` (`medida::letra` vale 13 sin escalar y `px` lo escala, como en el resto del archivo). Devolver `y_actual + px(46) + px(18) + px(medida::letra)`.

## Qué no hacer
- No tocar `ip_local`, `poner_red`, `resumen_de_red`, ni las demás funciones. Sin comentarios.

## Prueba
`tests/prueba_69_ip_publica.cpp` (casos «IpPublica69*»). El cambio 2 se comprueba solo con la compilación.
