# Pedido 66-87: `src/client/guardados.h`, buscar un guardado también por huella

Archivo que ya existe: devolvelo entero, con solo este cambio. No toques nada más.

Justo después de la línea
```cpp
ServidorGuardado* buscar_guardado(Guardados& guardados, const red::Direccion& direccion);
```
agregá esta declaración (la de 2 argumentos se queda igual):
```cpp
ServidorGuardado* buscar_guardado(Guardados& guardados, const red::Direccion& direccion,
                                  const cifrado::Huella::Bytes& huella);
```

Reglas: sin comentarios; no cambies includes ni ninguna otra línea.
