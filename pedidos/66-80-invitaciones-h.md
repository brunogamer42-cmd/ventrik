# Pedido 66-80: `src/server/invitaciones.h`, se va la declaración de tres argumentos

Archivo que ya existe: devolvelo entero, con solo este cambio. No toques nada más.

Borrá la línea
```cpp
void sumar_huella_lenta(InvitacionNueva& nueva, const protocolo::CodigoCorto& codigo, const protocolo::ConfigDeRed& red);
```
Queda solo la de cuatro argumentos (`..., const cifrado::Huella::Bytes& huella_servidor`), que no se toca.

Reglas: sin comentarios; no cambies ninguna otra línea.
