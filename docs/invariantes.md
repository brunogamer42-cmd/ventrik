# Invariantes técnicos

Reglas que no se rompen. Cada una dice a qué carpetas se aplica (`Carpetas:`, patrones separados por comas). Cuando una sesión o un pedido toca esas carpetas, el hook `tools/hooks/libreta_ordenes.py invariantes` le muestra solo esas reglas.

Cada regla nueva sale del filtro de diseño de cada paso o de una falla real. Tiene que tener una prueba que falle si se rompe; mientras no la tenga, dice `Prueba: pendiente`, y la próxima sesión que toque el área la crea por el método de combos.

Formato:

- una línea que empieza con dos numerales y el título corto;
- `Carpetas:` con los patrones;
- qué no se puede hacer y por qué;
- `Prueba:` con la ruta de la prueba, o `pendiente`.

## UPnP con el relay activado
Carpetas: src/relay/**, src/client/*relay*, src/client/conexion*, src/client/probar_desde_internet*, src/client/ui/hostear*, src/client/ui/programa*, src/client/prueba_en_curso*, src/server/servidor_red*, src/common/protocol/hostear*, src/common/protocol/caminos*, src/server/*directorio*, src/client/*directorio*, src/client/ui/explorar*, src/common/protocol/directorio*, src/common/protocol/ping_publico*, src/directory/**
Con el relay activado no se abre UPnP. Abrir UPnP con el relay activado hace que la conexión no ande (dato del dueño, 2026-11-17). Al hostear con relay, el camino es solo el relay; UPnP queda para cuando el relay está apagado. Vale para el servidor (con el relay prendido quita lo que había abierto) y para el botón de la prueba de afuera (no abre nada, ni un rato). Para el servidor, el relay marcado sin ningún relay en la lista cuenta como relay apagado y sí abre UPnP (decisión del dueño, 2026-11-27); el botón de la prueba de afuera, con el relay marcado, no abre nunca. Anotarse en un directorio, la comprobación y la prueba de puerto por el directorio no abren UPnP nunca.
Prueba: tests/prueba_servidor_red.cpp («UpnpConRelay69») y tests/prueba_hostear_red.cpp («PruebaAfueraSinUpnpConRelay69»)

## Una ficha nunca apunta a una dirección que no es pública
Carpetas: src/common/protocol/directorio*, src/directory/**, src/server/*directorio*, src/client/*directorio*, src/client/lista_guardada*, src/client/*explorar*, src/client/ui/explorar*
El directorio nunca publica, ni devuelve en el 113, una IP de esta PC (127.x), privada, CGNAT (100.64/10) o de enlace local, ni un relay con un camino así. Una anotación que llega desde sus «direcciones propias» sale con la `direccion_publica` configurada, y si no hay ninguna configurada se niega. El programa no acepta una ficha, ni de la lista ni de la copia guardada, que apunte a esas direcciones (`es_ficha_publica_aceptable` con `ReglasDeEnlace{}`), y descarta las que salen al resolver un nombre. Ningún camino de una ficha (directo, relay por IP o relay por nombre) lleva un puerto menor a 1024. `ArmadoDeLista` y `leer_lista_guardada` se llaman siempre con `ReglasDeEnlace{}`, también cuando el directorio es el de esta PC (127.0.0.1:7702): el permiso de esta PC vale para llegar al directorio, nunca para las fichas que devuelve. Por qué: si no, el servidor de la PC del dueño sale publicado con 127.0.0.1, un directorio ajeno hace que los programas recorran la red de la casa de quien mira o le peguen al puerto de correo o web de un tercero.
Prueba: tests/prueba_directorio_fichas.cpp («FichaPublicaConIpPrivadaNoPasa», «FichaPublicaConRelayEnLoopbackNoPasa», «RelayPorNombreConPuertoBajoNoPasa»), tests/prueba_directorio_mensajes.cpp («AnotadoConIpPrivadaNoPasa»), tests/prueba_directorio_partes.cpp («ArmadoDeListaRechazaFichaConIpPrivada»); 7.1: «AnotacionDesdeLaPropiaRedUsaLaIpPublica» (pendiente).

## La comprobación del directorio no abre un agujero en los topes
Carpetas: src/server/servidor_red*, src/server/proteccion*, src/server/*comprob*, src/server/*directorio*, src/common/protocol/relay*, src/common/protocol/ping_publico*
El pedido de comprobación (0xB4, 66 B) no cuenta como falla solo si está dentro de su tope (6 por minuto por IP, IPv6 por /64) y trae la huella de un directorio en el que el servidor se está anotando. Pasado el tope, incompleto a los 5 s, con otra versión o con una huella ajena, no se firma y cuenta como falla, igual que cualquier saludo malo. Hay un tope total de 20 firmas por minuto. Por qué: si no, cualquiera abre conexiones sin quedar bloqueado nunca y hace firmar a la HP sin parar.
Prueba: tests/prueba_ping_publico.cpp («PedidoDeComprobacionDe34BytesNoPasa»); 7.2: tests/prueba_servidor_red.cpp («ComprobacionDeMasCuentaComoFalla», «ComprobacionDentroDelTopeNoCuenta», «ComprobacionConHuellaAjenaCuentaComoFalla») (pendiente).

## Lo que se contesta sin cifrar nunca es más grande que la pregunta
Carpetas: src/common/protocol/ping_publico*, src/server/servidor_red*, src/relay/voz*, src/relay/prueba*
El pong público (18 B) es siempre más chico que el ping (48 B). La tabla de topes por IP tiene como mucho 4.096 entradas (IPv6 por /64), hay un tope total de 50 respuestas por segundo y no se contesta a un puerto de origen menor que 1024. Por qué: si no, el servidor o el relay sirven para agrandar un ataque con direcciones falsas, o se quedan sin memoria en XP.
Prueba: tests/prueba_ping_publico.cpp («PongNuncaMasGrandeQuePing»); 7.4: «PingPublicoConTopeTotal» (pendiente).

## El directorio no hace trabajo grande sin tope por IP
Carpetas: src/directory/**
La lista entera (versión distinta de la que se tiene) se manda como mucho 2 veces cada 10 minutos por IP (IPv6 por /64), con un tope total de subida por minuto. Una IP de anotación tiene como mucho 4 fichas (8 por /48) y un relay 32. Los reportes tienen tope de 5 por hora por IP y las consultas de 30. Pasado un tope, `negado` con los segundos de espera. En los primeros 360 s después de arrancar no manda la lista. Por qué: si no, unos pocos pedidos de 16 B tapan la subida de la casa del dueño, una sola IP llena la lista para todos, o un reinicio pisa las copias buenas con una lista vacía.
Prueba: pendiente (7.1/7.7) tests/prueba_directorio_topes.cpp («ListaEnteraConTopePorIp», «CincoFichasDesdeUnaIpNoPasan», «RecienArrancadoNoMandaLista»).

## La prueba de trabajo no frena la voz
Carpetas: src/server/*directorio*, src/server/servidor*, src/client/*directorio*
El servidor y el programa aceptan dificultad ≤ 20; si piden más, no se anotan o no piden en ese directorio y lo muestran. El servidor hace como mucho una prueba por directorio por hora. Los dos la calculan en un hilo con THREAD_PRIORITY_IDLE, nunca en el hilo de red, de la voz ni de la pantalla. Por qué: si no, un directorio ajeno deja sin voz a la HP de un núcleo.
Prueba: pendiente (7.2) «PruebaDeTrabajoConTopeDeDificultad».

## Una ficha por relay nunca lleva IP
Carpetas: src/common/protocol/directorio*, src/directory/**, src/server/*directorio*
Con el relay en uso (`usar_relay && !relays.empty()`, la misma regla que decide UPnP en servidor_red.cpp:18), la ficha anotada lleva solo el relay, sin puerto, y la ficha publicada no lleva `Direccion`. La lectura rechaza las dos cosas juntas. El relay de la ficha va sin nombre. Por qué: si no, se publica la IP que el relay esconde.
Prueba: tests/prueba_directorio_fichas.cpp («FichaAnotadaConPuertoYRelayNoPasa», «FichaPublicaPorRelayNoLlevaIp»).

## Mirar la lista no muestra la IP a los servidores
Carpetas: src/client/*explorar*, src/client/ui/explorar*, src/client/*ping*
El ping directo se manda solo al servidor que la persona eligió (al abrir su detalle); la lista sola no le manda nada a ningún servidor, y en la lista se ve «—». Los que van por relay sí se miden, porque el ping va al relay. Por qué: si no, cualquiera que anote un servidor junta la IP de todos los que miran la lista (decisión del dueño, 2026-11-27).
Prueba: pendiente (7.3) «ExplorarSinElegirNoMandaPings».
