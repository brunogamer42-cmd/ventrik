# Pedido: la nota del código corto sale solo cuando no hay relay

Archivo: `src/client/ui/invitar.cpp` (está entero en el contexto). Devolvelo **entero**, con todas las demás líneas exactamente iguales. Es un solo cambio, en la función `dibujar_invitaciones`.

## Cambio

En `dibujar_invitaciones`, dentro de `if (vista) {`, esta línea:

```cpp
                                          std::make_pair(true, Clave::invitar_nota_codigo)}) {
```

pasa a ser:

```cpp
                                          std::make_pair(vista->relay.empty(), Clave::invitar_nota_codigo)}) {
```

Con relay, el código corto sí encuentra el servidor, así que la nota sale solo si `vista->relay` está vacío.

## Qué no hacer

- Ningún otro cambio, ni de formato.
- Sin comentarios.
