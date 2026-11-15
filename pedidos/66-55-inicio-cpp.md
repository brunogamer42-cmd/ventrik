# Pedido 66-55: `src/client/ui/inicio.cpp`, qué dice la pantalla con un código corto

Archivo grande que ya existe: cambiá solo esto, con un bloque BUSCAR/REEMPLAZAR. No toques nada más.

Ya existen: `PantallaInicio::relay_del_codigo` (`std::string`, en `inicio.h`; vacío = no hay relay guardado), `Clave::inicio_enlace_codigo` (texto con `{1}`, que es el nombre del relay) y `Clave::inicio_enlace_codigo_sin_relay`. `con_datos(std::string_view plantilla, std::initializer_list<std::string_view> datos)` (en `common/textos.h`, ya se usa en este archivo) reemplaza `{1}`.

En `float invitacion(ImVec2 desde)`, hoy:
```cpp
        escribir_parrafo(t(lectura == cliente::LecturaDeInvitacion::enlace   ? Clave::inicio_enlace_leido
                           : lectura == cliente::LecturaDeInvitacion::codigo ? Clave::inicio_enlace_codigo
                                                                             : Clave::inicio_enlace_roto),
                         lectura == cliente::LecturaDeInvitacion::enlace   ? color::verde
                         : lectura == cliente::LecturaDeInvitacion::codigo ? color::amarillo
                                                                           : color::rojo,
                         interior, medida::letra_chica);
```
Tiene que quedar: el texto es
- con `lectura == codigo` y `pantalla_.relay_del_codigo` vacío: `t(Clave::inicio_enlace_codigo_sin_relay)`;
- con `lectura == codigo` y el nombre puesto: `con_datos(t(Clave::inicio_enlace_codigo), {pantalla_.relay_del_codigo})`;
- los otros dos casos, como hoy.
Armá el texto en un `std::string` antes de llamar a `escribir_parrafo`. El color y lo demás no cambian.

Reglas: sin comentarios; textos visibles solo de lang (esas claves); no cambies ninguna otra función.
