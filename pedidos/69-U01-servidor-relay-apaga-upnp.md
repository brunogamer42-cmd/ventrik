# Pedido 69-U01: con el relay prendido, el servidor no abre nada por UPnP

Archivo a devolver entero: `src/server/servidor_red.cpp` (está entero en el contexto). Todas las demás líneas exactamente iguales. No cambia ninguna firma ni ningún otro archivo.

## Qué pasa hoy
Con `config_red_.upnp` y `config_red_.usar_relay` los dos en verdadero, el servidor le pide al módem que abra su puerto por UPnP. Decisión del dueño: con el relay prendido no se intenta abrir nada por UPnP (y si había algo abierto, se quita). Con el relay apagado, UPnP vuelve a hacer lo que diga la casilla. La casilla guardada (`config_red_.upnp`) no se cambia: solo cambia lo que el servidor hace.

## Qué cambiar (solo esto)
1. En el `namespace {` que ya está al principio del archivo (después de `namespace ventrik::servidor {`), agregar:
   ```cpp
   bool con_upnp(const protocolo::ConfigDeRed& config) { return config.upnp && !config.usar_relay; }
   ```
2. En `void Servidor::pedir_upnp()`, las dos veces que dice `config_red_.upnp` pasan a ser `con_upnp(config_red_)`.
3. En `void Servidor::atender_upnp(Instante ahora)`, las dos veces que dice `config_red_.upnp` pasan a ser `con_upnp(config_red_)`.
4. Donde el dueño cambia la config de red en vivo, hoy dice:
   ```cpp
         if (vieja.upnp != config.upnp) {
           pedir_upnp();
         }
   ```
   y pasa a ser:
   ```cpp
         if (con_upnp(vieja) != con_upnp(config_red_)) {
           pedir_upnp();
         }
   ```

## Qué no hacer
- No tocar `config_red_` ni lo que se guarda en la base. No tocar otras funciones. Sin comentarios.

## Prueba
`UpnpConRelay69*` en `tests/prueba_servidor_red.cpp`, más las dos de UPnP que ya existen en ese archivo (`Con UPnP marcado*` y `Marcar UPnP en vivo*`).
