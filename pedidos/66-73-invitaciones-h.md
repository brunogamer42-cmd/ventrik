# Pedido 66-73: `src/server/invitaciones.h`, la huella lenta se ata a la huella del servidor

Archivo que ya existe: devolvelo entero, con solo este cambio. No toques nada más (la versión de tres argumentos queda; se borra en otro pedido).

Después de la declaración
```cpp
void sumar_huella_lenta(InvitacionNueva& nueva, const protocolo::CodigoCorto& codigo, const protocolo::ConfigDeRed& red);
```
agregá:
```cpp
void sumar_huella_lenta(InvitacionNueva& nueva, const protocolo::CodigoCorto& codigo, const protocolo::ConfigDeRed& red,
                        const cifrado::Huella::Bytes& huella_servidor);
```
`cifrado::Huella` ya llega por `server/base.h`. La define `invitaciones.cpp` en otro pedido.

Reglas: sin comentarios; no cambies includes ni ninguna otra declaración.
