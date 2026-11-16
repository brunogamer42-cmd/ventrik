# Pedido 69-C06: una IPv4 escrita como [::ffff:a.b.c.d] sirve para conectar

Archivo a devolver entero: `src/common/red/red.cpp`. No cambia `red.h`. Son 7 cambios de una línea; el resto del archivo queda idéntico, línea por línea.

`normalizada(const Direccion&)` ya existe (declarada en `red.h`): convierte una IPv6 `::ffff:a.b.c.d` en IPv4. `a_sockaddr` ya la usa. Falta que el socket se abra con la familia normalizada y que la comparación con el origen use las dos normalizadas.

1. En `Socket conectar_udp(...)`: `if (origen != nullptr && origen->familia != destino.familia) {` pasa a `if (origen != nullptr && normalizada(*origen).familia != normalizada(destino).familia) {`
2. En `Socket conectar_udp(...)`: `nuevo_socket(destino.familia, true)` pasa a `nuevo_socket(normalizada(destino).familia, true)`.
3. En `Socket conectar(...)`: `if (origen != nullptr && origen->familia != destino.familia) {` pasa a `if (origen != nullptr && normalizada(*origen).familia != normalizada(destino).familia) {`
4. En `Socket conectar(...)`: `nuevo_socket(destino.familia)` pasa a `nuevo_socket(normalizada(destino).familia)`.
5. En `conectar_a_alguna(...)`: `if (origen == nullptr || candidato.familia == origen->familia) pendientes.push_back(candidato);` pasa a `if (origen == nullptr || normalizada(candidato).familia == normalizada(*origen).familia) pendientes.push_back(candidato);`
6. En `conectar_a_alguna(...)`: `Socket nuevo = nuevo_socket(destino.familia);` pasa a `Socket nuevo = nuevo_socket(normalizada(destino).familia);`
7. En `Socket empezar_a_conectar(const Direccion& destino)`: `nuevo_socket(destino.familia)` pasa a `nuevo_socket(normalizada(destino).familia)`.

`conectar_a_alguna` sigue devolviendo en `Conectado::destino` la dirección tal como vino. No tocar nada más. Sin comentarios.

## Prueba
`tests/prueba_69_comun_mapeada.cpp`, caso «Mapeada: una IPv4 escrita como IPv6 sirve para conectar...».
