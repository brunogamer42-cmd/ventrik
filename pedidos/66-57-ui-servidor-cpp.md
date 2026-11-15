# Pedido 66-57: `src/client/ui/servidor.cpp`, "por el relay" en la barra de abajo

Archivo grande que ya existe: cambiá solo esto, con un bloque BUSCAR/REEMPLAZAR. No toques nada más.

Ya existen: `PantallaServidor::por_relay` (`bool`, en `servidor.h`) y `Clave::servidor_por_relay` ("por el relay").

En `void estado()`, hoy:
```cpp
    x = escribir_en(x, medio, pantalla_.direccion, color::texto2) + px(24);
```
Tiene que quedar:
```cpp
    x = escribir_en(x, medio, pantalla_.direccion, color::texto2) + px(pantalla_.por_relay ? 8 : 24);
    if (pantalla_.por_relay) {
      x = escribir_en(x, medio, t(Clave::servidor_por_relay), color::apagado) + px(24);
    }
```
Nada más cambia.

Reglas: sin comentarios; textos visibles solo de lang (esa clave); sin animaciones; no cambies ninguna otra función.
