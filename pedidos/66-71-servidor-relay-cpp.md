# Pedido 66-71: `src/server/servidor_relay.cpp`, anotar en el relay todas las invitaciones con código

Archivo que ya existe: devolvelo entero, con solo este cambio. No toques nada más.

En `Servidor::pedir_codigos()`, dentro de la función que se le pasa a `base_.pedir`, la línea
```cpp
    auto activos = base.huellas_lentas(huella, cuando);
```
pasa a ser
```cpp
    auto activos = base.huellas_lentas(cuando);
```
`Base::huellas_lentas(std::uint64_t ahora_ms)` ya existe en `server/base.h`: devuelve las huellas lentas de todas las invitaciones activas, ya no las de un relay. `huella` se sigue capturando porque la respuesta revisa `puente_.anotado_en() == huella`.

Reglas: sin comentarios; no cambies ninguna otra línea.
