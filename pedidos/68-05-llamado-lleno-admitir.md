# Pedido: revisar_saludo dice "lleno" cuando el servidor no tiene lugar (src/relay/puentes_admitir.cpp)

Archivo: `src/relay/puentes_admitir.cpp` (está entero en el contexto). Devolvelo entero. `src/relay/puentes.h` ya tiene `enum class Llamado { esperar, avisar_al_servidor, cortar, lleno };`.

## Por qué

Hoy `Puentes::revisar_saludo` devuelve `Llamado::cortar` también cuando el servidor existe pero no tiene lugar, y quien lo llama anota eso como un fallo de la IP (a los 5, la bloquea 5 minutos). Un atacante que llena los lugares a medias hace bloquear a la gente de verdad.

## Qué cambiar, solo en `Puentes::revisar_saludo`

1. Separá la condición `if (tabla.bloqueada(destino->id, puente.ip, ahora) || destino->cuota.agotada(ahora))` en dos:
   - `tabla.bloqueada(destino->id, puente.ip, ahora)` sigue devolviendo `Llamado::cortar`;
   - `destino->cuota.agotada(ahora)` devuelve `Llamado::lleno`.
2. El `if` de los topes (`contar(destino->id, EtapaPuente::esperando_datos) >= opciones_.medias_por_servidor || contar(destino->id, EtapaPuente::unido) >= opciones_.otras_por_servidor || !cabe_ip(puente.ip, true, opciones_.otras_por_ip)`) devuelve `Llamado::lleno` en vez de `Llamado::cortar`.

Todo lo demás de la función queda igual: la clase de saludo equivocada, el servidor que no está y el fallo de `cifrado::aleatorio` siguen devolviendo `Llamado::cortar`.

## Qué no hacer

- No cambies `cabe_ip`, `admitir` ni ninguna otra función. Sin comentarios.
