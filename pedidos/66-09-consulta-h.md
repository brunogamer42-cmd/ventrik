# Pedido 66-09: exigir la huella en `src/relay/consulta.h`

Archivo: `src/relay/consulta.h` (clase `ConexionDeConsulta`). Se agregan dos funciones en línea a la parte pública; todo lo demás queda letra por letra.

## El cambio

Justo después de la línea de hoy

```cpp
  bool cifrada() const { return cifrada_; }
```

se agregan:

```cpp
  bool exigir_huella(const cifrado::Huella& huella) {
    if (tls_) {
      tls_->exigir_huella(huella);
    }
    return tls_ != nullptr;
  }
  bool huella_confirmada() const { return tls_ && tls_->huella_confirmada(); }
```

- En `common/cifrado/tls.h`, `SesionTls::exigir_huella(const Huella& esperada)` devuelve `void` y `bool huella_confirmada() const` existe: por eso la de acá devuelve `tls_ != nullptr`.
- `tls_` es el `std::unique_ptr<cifrado::SesionTls>` privado que ya existe. `cifrado::Huella` ya llega por `common/cifrado/tls.h`.
- La usa el lado cliente (servidor y programa que consultan a un relay): se llama justo después de construir la conexión, antes del primer `avanzar`. Con una huella distinta, el apretón de manos falla y la consulta nunca queda cifrada.

## Qué no hacer

- Nada de comentarios. No toques ninguna otra línea ni los includes.
- No cambies `consulta.cpp`.
- Devolvé `src/relay/consulta.h` entero.
