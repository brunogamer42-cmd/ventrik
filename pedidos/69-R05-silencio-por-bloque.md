# Pedido 69-R05: el silencio del registro del relay va por /48 y avisa una vez cuando la tabla se llena

Archivo a devolver entero: `src/relay/registro_relay.cpp`. No cambia `registro_relay.h` ni ninguna firma. `bloque_de(const red::Direccion&, std::uint8_t bits)` está en `relay/filtros.h` (ya incluido) y devuelve `red::ClaveDeIp`: en IPv6 da el bloque de esos bits; en IPv4, con 48, da la IP entera.

## Qué cambiar (solo esto), en `void RegistroDelRelay::avisar(EventoRelay evento, const red::Direccion& ip, Instante ahora)`

1. La llave pasa de `std::make_pair(static_cast<int>(evento), red::clave_de_ip(ip))` a `std::make_pair(static_cast<int>(evento), bloque_de(ip, 48))`.

2. Hoy, si después de borrar los vencidos el mapa sigue lleno, la función hace `return` sin escribir nada. En vez de eso:
   - Usar una llave especial `std::make_pair(static_cast<int>(EventoRelay::cantidad), red::ClaveDeIp{})` (ningún evento real la usa, porque la función sale al principio si `evento >= EventoRelay::cantidad`).
   - Si esa llave no está en `silencio_`, o está pero `ahora - su instante >= kSilencioPorIp`: guardarla con `ahora` (aunque el mapa quede con una entrada de más) y escribir una sola línea con `registro_.agregar(...)`: `std::string(texto(idioma_, Clave::relay_avisos_perdidos)) + " " + std::string(texto(idioma_, clave_de(evento))) + " " + red::a_texto(ip)`.
   - Si no, no escribir nada.
   - En los dos casos, `return` (no se guarda la llave del evento).

3. El resto queda igual: si la llave ya está y no pasaron `kSilencioPorIp`, no se escribe; si no, se guarda `silencio_[llave] = ahora` y se escribe la línea de siempre.

## Qué no hacer
- No tocar las otras funciones del archivo (`clave_de`, `ArchivoDeRegistro`, el otro `avisar`, `veces`).
- No escribir textos en el código: solo los de `texto(idioma_, ...)`.
- Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete.

## Prueba
`tests/prueba_69_relay_registro.cpp`, casos «Arreglos 69 del relay: el silencio del registro va por /48 y avisa una vez cuando se llena» y «El registro del relay: la tabla de silencios no pasa de su tope» (ahora espera la línea de avisos perdidos); los demás «El registro del relay…» de `tests/prueba_relay_partes.cpp` tienen que seguir pasando.
