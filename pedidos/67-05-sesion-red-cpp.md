# 67-05: la sesión publica la red del servidor (src/client/sesion.cpp)

Devolvé `src/client/sesion.cpp` entero. Un solo cambio: en el `switch` de los mensajes que llegan del servidor, junto a `case TipoMensaje::config_de_archivos: return publicar_si(protocolo::ConfigDeArchivosDelServidor{});`, agregar

```
case TipoMensaje::config_de_red:
  return publicar_si(protocolo::ConfigDeRedDelServidor{});
```

`protocolo::ConfigDeRedDelServidor` ya está en `Novedad` (`client/sesion.h`) y se lee con el lector único como los demás. No cambies nada más. Sin comentarios.

Prueba: `tests/prueba_sesion_red.cpp`, las dos «Sesión y red: ...».
