# Pedido 66-94: `src/client/sesion.h`, que la sesión pueda borrar el código buscado

Archivo que ya existe: devolvelo entero, con solo este cambio. No toques nada más.

La línea
```cpp
  const OpcionesSesion opciones_;
```
pasa a
```cpp
  OpcionesSesion opciones_;
```

Por qué: `Sesion::correr` va a borrar con `cifrado::borrar` el código de `opciones_.buscar_codigo` apenas lo usa.

Reglas: sin comentarios; no cambies includes ni ninguna otra línea.
