# Pedido 66-32: `src/server/servidor.h`, cinco privados nuevos de `Servidor`

Cambio chico en una cabecera que ya existe. No se toca nada más.

## Qué cambiar

En la clase `Servidor`, en la parte privada, justo después de la línea

```cpp
  void atender_red(Instante ahora);
```

se suman estas cinco declaraciones, tal cual:

```cpp
  bool puede_conectarse(const red::Direccion& ip);
  bool sumar_conexion(red::Socket socket, const red::Direccion& origen, std::optional<protocolo::Pase32> por_relay);
  void atender_puente(Instante ahora);
  void sin_voz(std::uint32_t id);
  void pedir_codigos();
```

`protocolo::Pase32`, `red::Direccion`, `red::Socket` e `Instante` ya están visibles por los includes que tiene (`server/puente_relay.h`, `common/red/red.h`, `<optional>`, `<cstdint>`). No agregues includes.

## Qué no hacer

- Nada de comentarios. No cambies ni borres ninguna otra línea. No definas las funciones (van en otros archivos).
