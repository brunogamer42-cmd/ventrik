# Pedido 66-34b: `src/server/servidor.cpp`, la voz se da de alta sin IP

Archivo grande que ya existe: cambiá solo esto, con un bloque BUSCAR/REEMPLAZAR. No toques nada más.

`Voz` tiene dos `alta` (server/voz.h): la vieja `alta(std::uint32_t id, IpDeTope ip, std::uint32_t canal, Instante ahora, const Derivar& derivar)` y la nueva `alta(std::uint32_t id, std::uint32_t canal, Instante ahora, const Derivar& derivar)`. Hay que usar la nueva.

## Cambio

En `Servidor::entrar_a_canal`, estas dos líneas:

```cpp
  } else if (const auto clave = voz_->alta(conexion.id, ip_de_tope(conexion.origen), pedido->canal, Reloj::now(),
                                           derivar_de(*conexion.tls))) {
```

pasan a:

```cpp
  } else if (const auto clave = voz_->alta(conexion.id, pedido->canal, Reloj::now(), derivar_de(*conexion.tls))) {
```

## Qué no hacer

- Nada de comentarios. No cambies ninguna otra línea. `ip_de_tope` se sigue usando en otras partes del archivo: no lo borres.
