# Pedido: guardar la configuración de red de la primera invitación (2 de 3)

Archivo: `src/client/ui/programa.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Es un solo cambio de un bloque; nada más.

## Dónde

En la función `crear_mi_servidor(Creacion creacion)` de la clase `Programa`, justo después de la línea

```cpp
    nuevo.red.solo_con_invitacion = creacion.solo_con_invitacion;
```

## Cambio

Agregá esta línea:

```cpp
    red_de_primera_ = nuevo.red;
```

(`red_de_primera_` es un miembro `protocolo::ConfigDeRed` que ya existe.)

## Qué no hacer

- Ningún otro cambio, ni de formato.
- Sin comentarios.
