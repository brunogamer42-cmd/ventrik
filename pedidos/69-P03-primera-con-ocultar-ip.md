# Pedido: guardar la configuración de red de la primera invitación (1 de 3)

Archivo: `src/client/ui/programa.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Es un solo cambio de un bloque; nada más.

## Dónde

En los miembros de la clase `Programa`, al final del archivo, justo después de la línea `  cifrado::Huella::Bytes huella_de_primera_{};`.

## Cambio

Agregá esta línea (miembro nuevo):

```cpp
  protocolo::ConfigDeRed red_de_primera_;
```

`protocolo::ConfigDeRed` ya está declarado en `common/protocol/caminos.h`, que el archivo ya incluye por otros encabezados; no agregues `#include`.

## Qué no hacer

- Ningún otro cambio, ni de formato.
- Sin comentarios.
