# Pedido 69-C05: una IPv4 escrita como [::ffff:a.b.c.d] sirve para atar sockets

Archivo a devolver entero: `src/common/red/red.cpp`. No cambia `red.h`. Son 4 cambios de una línea; el resto del archivo queda idéntico, línea por línea.

`normalizada(const Direccion&)` ya existe (declarada en `red.h`): convierte una IPv6 `::ffff:a.b.c.d` en IPv4. Los sockets IPv6 se abren con `IPV6_V6ONLY`, así que una IPv4 escrita como IPv6 tiene que abrir un socket IPv4.

1. `Armado a_sockaddr(const Direccion& direccion) {` pasa a ser estas dos líneas:
   `Armado a_sockaddr(const Direccion& original) {`
   `  const Direccion direccion = normalizada(original);`
2. En `Socket escuchar(const Direccion& donde)`: `nuevo_socket(donde.familia)` pasa a `nuevo_socket(normalizada(donde).familia)`.
3. En `Socket abrir_udp(const Direccion& donde)`: `nuevo_socket(donde.familia, true)` pasa a `nuevo_socket(normalizada(donde).familia, true)`.
4. En `Socket abrir_udp_compartido(const Direccion& donde)`: `nuevo_socket(donde.familia, true)` pasa a `nuevo_socket(normalizada(donde).familia, true)`.

No tocar nada más: ni `conectar`, ni `conectar_udp`, ni `conectar_a_alguna`, ni `empezar_a_conectar` (van en otro pedido), ni `leer_direccion`. Sin comentarios.

## Prueba
`tests/prueba_69_comun_mapeada.cpp`, caso «Mapeada: una IPv4 escrita como IPv6 sirve para escuchar y para UDP».
