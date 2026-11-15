# 67-24: el servidor le avisa al dueño cuando cambia el UPnP (src/server/servidor_red.cpp)

Archivo: `src/server/servidor_red.cpp`. Cambiá **solo** lo que dice acá; ninguna otra línea cambia. No toques `servidor.h`.

`void avisar_config_de_red();` ya es miembro de `Servidor` (declarado en servidor.h, definido en servidor.cpp): le manda la configuración y el estado de la red a cada dueño conectado.

## Cambio

En `void Servidor::atender_upnp(Instante ahora) {`, dentro del bloque `if (respuesta) {`, después de la línea
```cpp
    renovar_upnp_ = estaba_pendiente ? Instante::min() : config_red_.upnp ? ahora + kRenovarUpnp : Instante::max();
```
agregá, como última línea del bloque:
```cpp
    avisar_config_de_red();
```

## Reglas
Sin comentarios; nada de memcpy, strcpy, sprintf ni new/delete; tiene que compilar con /W4 /WX en VS2022 y en v141_xp (C++17 de VS2017). No cambies ninguna otra línea.

## Prueba
`tests/prueba_servidor_red.cpp`: «Marcar UPnP en vivo mientras el modem todavía trabaja queda pendiente, abre el puerto y le avisa al dueño, y desmarcarlo lo quita».
