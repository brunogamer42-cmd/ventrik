# Pedido 69-R03: los intentos rechazados no crean cuotas por IP y una cuota gastada no se borra para hacer lugar

Archivo a devolver entero: `src/relay/servidores.cpp`. No cambia `servidores.h` ni ninguna firma. `CuotaDiaria` (en `src/relay/cuentas.h`) ya tiene `std::uint64_t usados(Instante ahora)`, que dice cuántos bytes lleva usados en las últimas 24 h.

## Qué cambiar (solo esto)

1. En `bool TablaDeServidores::hay_cuota_para(const red::Direccion& ip, Instante ahora)`, el bloque `if (cuota_por_ip_.size() >= kMaximoCuotasPorIp) { for (...) { ... erase ... } }` y el `if (cuota_por_ip_.size() >= kMaximoCuotasPorIp) return false;` que lo sigue se reemplazan por esto: cuando el mapa está lleno, buscar UNA sola entrada para borrar: la de menor `usados(ahora)` entre las que no usa ningún servidor anotado (la misma comprobación de hoy, con `std::any_of` y `servidor::clave_de_tope(s->ip) == clave_actual`) y que no están `agotada(ahora)`. Si hay una, borrar solo esa; si no hay ninguna, devolver `false`. Las demás entradas no se borran. El resto de la función (el `find` del principio y el `emplace` del final con `CuotaDiaria(opciones_.cuota_diaria_ip)`) queda igual.

2. En `ResultadoAnotar TablaDeServidores::anotar(...)`, en la parte del servidor nuevo (después del bloque `if (ServidorAnotado* viejo = por_huella(huella)) { ... }`), la línea
   `if (!hay_cuota_para(ip, ahora)) { resultado.anotacion = Anotacion::cuota; return resultado; }`
   deja de ir primera y pasa a ir justo después de la línea `if (!cubetas_dejan(ip, ahora)) { ... demasiado_rapido ... }` y antes de `if (ceder) { ... erase ... }`. El orden queda: `topes_dejan` (lleno), el lugar para ceder (lleno), `cubetas_dejan` (demasiado_rapido), `hay_cuota_para` (cuota), y recién ahí se borra el cedido y se crea el nuevo. La parte del `viejo` (reemplazo) no cambia.

## Qué no hacer
- No tocar `topes_dejan`, `cubetas_dejan`, la parte del reemplazo ni ninguna otra línea.
- Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete.

## Prueba
`tests/prueba_relay_partes.cpp`, casos «Arreglos 69 del relay: los intentos rechazados no borran la cuota gastada de una IP» y «Arreglos 69 del relay: con la tabla de cuotas llena se borra la menos usada», más los casos «La tabla de servidores del relay…» (en especial «cuota diaria por servidor y por IP» y «no guarda cuotas de mas de 256 IPs»), «Las consultas del relay…» y «Los arreglos del relay…», que tienen que seguir pasando.
