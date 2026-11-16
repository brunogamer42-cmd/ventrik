# Pedido 69-S02: las personas del relay que no entran en los puentes a medio abrir esperan su turno

Archivo a devolver entero: `src/server/puente_relay_personas.cpp`. No cambia ninguna firma. `puente_relay.h` ya tiene el miembro `std::vector<protocolo::RelayPersonaNueva> por_abrir_;` (y `cerrar()` ya lo vacía).

## Qué pasa hoy
`recibir_personas` saca de `consulta_->tomar_personas()` todas las personas juntas y llama `datos_.abrir(...)` con cada una; `abrir` rechaza cuando ya hay `kPuentesAMedioAbrir` (4) puentes a medio abrir, y esas personas se pierden sin reintento.

## Qué cambiar (solo esto)

1. En `void PuenteRelay::recibir_personas(Instante ahora, const PuedeEntrar& puede_entrar)`:
   - Pasar todo lo que devuelve `consulta_->tomar_personas()` al final de `por_abrir_`, sin dejar que `por_abrir_` pase de `kPersonasEnEspera` (las que no entran se descartan).
   - Recorrer `por_abrir_` desde el principio mientras `datos_.a_medio_abrir() < kPuentesAMedioAbrir`. Cada persona recorrida sale de `por_abrir_` y se trata exactamente como hoy: se descarta si no hay `anotado`, si `entregadas_` ya llegó al tope (`std::min(anotado->tope_personas, tope_conexiones_)`), si su pase ya está en `entregadas_`, si `puede_entrar` está vacío o la rechaza, o si `datos_.abrir(...)` devuelve false; si no, `entregadas_[persona.pase] = Entregada{persona.ip, false};`.
   - Las que no se llegaron a recorrer quedan en `por_abrir_`, en el mismo orden, para la próxima llamada (se la llama en cada vuelta de `atender`).
   - Sacar las recorridas con un solo `erase` del principio al terminar (no borrar de a una dentro del bucle).
2. En `void PuenteRelay::olvidar()`, justo debajo de `entregadas_.clear();`, agregar `por_abrir_.clear();`.

## Qué no hacer
- No tocar ninguna otra función del archivo.
- Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete.

## Prueba
`tests/prueba_puente.cpp`, caso «Filtro69S01 puente relay: si llegan mas personas que puentes a medio abrir, las demas esperan su turno» (el relay falso manda 12 personas de una; la del puerto 1000 no puede entrar y las otras 11 tienen que llegar), más «Puente relay*», «Filtro6677*» y «Filtro6682*», que tienen que seguir pasando.
