# Pedido: el relay anota la IP del servidor junto al testigo (src/relay/consultas_anotar.cpp)

Archivo: `src/relay/consultas_anotar.cpp` (está entero en el contexto). Devolvelo entero. `src/relay/voz.h` ya tiene `void servidor_nuevo(std::uint32_t servidor, const std::array<std::uint8_t, protocolo::kBytesTestigo>& testigo, const red::Direccion& ip);`.

## Qué cambiar, y nada más

En la línea

```cpp
  contexto.voz.servidor_nuevo(nuevo.id, nuevo.testigo);
```

pasá `ip` como tercer argumento: `contexto.voz.servidor_nuevo(nuevo.id, nuevo.testigo, ip);`. Es la variable que ya está en esa función (la de `anotado.ip_publica = ip;`), con la dirección de la conexión TLS del servidor.

## Qué no hacer

- No cambies ninguna otra línea. Sin comentarios.
