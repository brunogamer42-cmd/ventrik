# Pedido 66-37: `src/server/puente_relay.h`, se sacan las cuatro viejas

Archivo que ya existe (va en el contexto): cambiá solo esto, con un bloque BUSCAR/REEMPLAZAR. Nada más.

## Cambio

En la clase `PuenteRelay` se borran estas cuatro funciones viejas en línea (y la línea en blanco que queda de más), sin tocar ninguna otra:

```cpp
  bool iniciar(const protocolo::ConfigDeRed&) { return false; }
  std::vector<const red::Socket*> sockets() const { return {}; }
  void atender(Instante) {}
  void atender_udp(const protocolo::ControlUdp&, const red::Direccion&, Instante) {}
```

Ya nadie las usa: `servidor.cpp` y `servidor_red.cpp` usan `iniciar(config, identidad, enviar, ahora)`, `para_leer`, `para_escribir`, `atender(ahora, puede_entrar)` y `atender_control`.

## Qué no hacer

- Nada de comentarios. No cambies ninguna otra declaración, miembro ni include.
