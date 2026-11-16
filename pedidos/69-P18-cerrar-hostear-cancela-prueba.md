# Pedido: cerrar Hostear cancela la prueba desde internet

Archivo: `src/client/ui/programa.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Es un solo cambio, en la función `cuadro()`.

## Cambio

En `cuadro()`, dentro de `if (en_hostear_) {`, estas líneas:

```cpp
      if (!en_hostear_) {
        ui::olvidar_invitacion(hostear_.invitar);
```

pasan a ser:

```cpp
      if (!en_hostear_) {
        prueba_red_.cancelar();
        ui::olvidar_invitacion(hostear_.invitar);
```

## Qué no hacer

- Ningún otro cambio, ni de formato.
- Sin comentarios.
