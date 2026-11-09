# Pedido: bajados.cpp, segunda corrida de los arreglos (borrador + dos correcciones)

Archivo: `src/client/bajados.cpp`. El borrador está en el contexto (`pedidos/bajados-arreglos-borrador.cpp`) y cumple el pedido `pedidos/bajados-arreglos.md` (también en el contexto) salvo dos cosas. Devolvé el borrador **entero**, igual salvo estas dos correcciones:

## Corrección 1: el `||` se saltea la llamada

En `Recordados::tomar` hay tres líneas de la forma

```cpp
guardar_pendiente_ = guardar_pendiente_ || recordar_bajada(guardados, servidor, std::move(b));
guardar_pendiente_ = guardar_pendiente_ || olvidar_bajada(guardados, servidor, r.pedido.archivo);
guardar_pendiente_ = guardar_pendiente_ || olvidar_bajada(guardados, servidor, id);
```

Cuando `guardar_pendiente_` ya es `true`, `||` no llama a `recordar_bajada` ni a `olvidar_bajada`: el segundo archivo comprobado no se recuerda (la prueba "Un pedido en curso no se repite…" falla en `bajada_de(guardados, servidor, adjunto_grande.id) != nullptr`). Invertí el orden en las tres: `guardar_pendiente_ = recordar_bajada(...) || guardar_pendiente_;` (y lo mismo con las dos de `olvidar_bajada`).

## Corrección 2: el último aviso del hilo, siempre

Al final de `Comprobador::correr`, después del `for`, hoy dice

```cpp
  if (al_terminar_ && !listos_.empty()) {
    al_terminar_();
  }
```

Eso lee `listos_` sin el candado y no avisa si los resultados ya se tomaron. Tiene que ser

```cpp
  if (al_terminar_) {
    al_terminar_();
  }
```

(así el que usa el comprobador se entera siempre de que quedó sin trabajo y puede guardar).

## Qué no hacer

- Ningún otro cambio. Sin comentarios, sin tabulaciones.
