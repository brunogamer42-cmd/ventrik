# Pedido 66-83: `src/server/puente_datos.cpp`, borrar el saludo con el pase después de mandarlo

Archivo que ya existe: devolvelo entero, con solo este cambio. No toques nada más.

En el `case red::Conectando::listo:`:
1. `const auto saludo = protocolo::armar_saludo({protocolo::ClaseDeSaludo::datos, abriendo.pase});` pasa a ser `auto saludo = ...` (sin `const`; es un `std::array<std::uint8_t, kBytesSaludoBinario>`).
2. Justo después de la línea del `send(...)` (la que guarda `mandado`), agregá `cifrado::borrar(saludo);` para que el pase no quede en la pila, salga bien o mal el envío (el `if` que sigue solo compara `mandado` con `saludo.size()`, que no cambia).

`cifrado::borrar(gsl::span<std::uint8_t>)` ya llega por `common/cifrado/secreto.h`, incluido.

Reglas: sin comentarios; no cambies ninguna otra línea.
