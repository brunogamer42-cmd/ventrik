# Invariantes técnicos

Reglas que no se rompen. Cada una dice a qué carpetas se aplica (`Carpetas:`, patrones separados por comas). Cuando una sesión o un pedido toca esas carpetas, el hook `tools/hooks/libreta_ordenes.py invariantes` le muestra solo esas reglas.

Cada regla nueva sale del filtro de diseño de cada paso o de una falla real. Tiene que tener una prueba que falle si se rompe; mientras no la tenga, dice `Prueba: pendiente`, y la próxima sesión que toque el área la crea por el método de combos.

Formato:

- una línea que empieza con dos numerales y el título corto;
- `Carpetas:` con los patrones;
- qué no se puede hacer y por qué;
- `Prueba:` con la ruta de la prueba, o `pendiente`.

## UPnP con el relay activado
Carpetas: src/relay/**, src/client/*relay*, src/client/conexion*, src/client/probar_desde_internet*, src/client/ui/hostear*, src/client/ui/programa*, src/client/prueba_en_curso*, src/server/servidor_red*, src/common/protocol/hostear*, src/common/protocol/caminos*
Con el relay activado no se abre UPnP. Abrir UPnP con el relay activado hace que la conexión no ande (dato del dueño, 2026-11-17). Al hostear con relay, el camino es solo el relay; UPnP queda para cuando el relay está apagado. Vale para el servidor (con el relay prendido quita lo que había abierto) y para el botón de la prueba de afuera (no abre nada, ni un rato). Para el servidor, el relay marcado sin ningún relay en la lista cuenta como relay apagado y sí abre UPnP (decisión del dueño, 2026-11-27); el botón de la prueba de afuera, con el relay marcado, no abre nunca.
Prueba: tests/prueba_servidor_red.cpp («UpnpConRelay69») y tests/prueba_hostear_red.cpp («PruebaAfueraSinUpnpConRelay69»)
