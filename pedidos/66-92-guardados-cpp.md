# Pedido 66-92: `src/client/guardados.cpp`, no guardar una conexión solo por relay sin relay guardable

Archivo que ya existe: devolvelo entero. Solo cambia la función `recordar`; todo lo demás queda exactamente igual.

Problema: si la conexión fue solo por relay, `servidor.direccion` es la dirección del relay. Si el relay falta o no es guardable, `limpiar` lo descarta y queda una entrada sin relay en la dirección del relay: `buscar_guardado` (3 argumentos) la encuentra con cualquier huella y `chocan` borra todas las otras entradas de ese relay.

## Cambio

En `guardados.h` ya está declarada `bool recordar(Guardados& guardados, ServidorGuardado servidor, bool solo_por_relay);` (además de la de 2 argumentos).

1. La función que hoy es `bool recordar(Guardados& guardados, ServidorGuardado servidor)` pasa a ser la de 3 argumentos, con el mismo cuerpo, y con esto al principio, antes de todo lo demás:
```cpp
  if (solo_por_relay && (!servidor.caminos.relay || !es_relay_guardable(*servidor.caminos.relay))) {
    return false;
  }
```
2. Justo después, una de 2 argumentos que llama a la otra:
```cpp
bool recordar(Guardados& guardados, ServidorGuardado servidor) {
  return recordar(guardados, std::move(servidor), false);
}
```

`es_relay_guardable` ya existe en el espacio sin nombre de este archivo: usala, no escribas otra.

## Qué no hacer
- No cambies `limpiar`, `chocan`, `buscar_guardado` ni ninguna otra función.
- Con `solo_por_relay == false` todo sigue igual que hoy (un relay no guardable se descarta y el servidor se guarda sin relay).
- Sin comentarios; nada de memcpy/strcpy/sprintf/new/delete; C++17 de VS 2017.
