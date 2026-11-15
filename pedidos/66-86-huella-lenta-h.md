# Pedido 66-86: `src/common/protocol/huella_lenta.h`, se va la declaración atada al relay

Archivo que ya existe: devolvelo entero, con solo este cambio. No toques nada más.

Borrá la declaración
```cpp
std::optional<std::array<std::uint8_t, kBytesHuellaLenta>> huella_lenta(const CodigoCorto& codigo,
                                                                       const cifrado::Huella::Bytes& huella_relay);
```
Quedan `huella_lenta(const CodigoCorto&)`, `prueba_lenta` y `prueba_lenta_valida`, sin tocar.

Reglas: sin comentarios; no cambies includes ni ninguna otra línea.
