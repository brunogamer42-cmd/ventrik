# Pedido 66-91: `src/client/guardados.h`, recordar sabiendo si la conexión fue solo por relay

Archivo que ya existe: devolvelo entero, con solo este cambio. No toques nada más.

Justo después de la línea
```cpp
bool recordar(Guardados& guardados, ServidorGuardado servidor);
```
agregá esta declaración (la de 2 argumentos se queda igual, sin argumento por defecto):
```cpp
bool recordar(Guardados& guardados, ServidorGuardado servidor, bool solo_por_relay);
```

Reglas: sin comentarios; no cambies includes ni ninguna otra línea.
