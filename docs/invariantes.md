# Invariantes técnicos

Reglas que no se rompen. Cada una dice a qué carpetas se aplica (`Carpetas:`, patrones separados por comas). Cuando una sesión o un pedido toca esas carpetas, el hook `tools/hooks/libreta_ordenes.py invariantes` le muestra solo esas reglas.

Cada regla nueva sale del filtro de diseño de cada paso o de una falla real. Tiene que tener una prueba que falle si se rompe; mientras no la tenga, dice `Prueba: pendiente`, y la próxima sesión que toque el área la crea por el método de combos.

Formato:

- una línea que empieza con dos numerales y el título corto;
- `Carpetas:` con los patrones;
- qué no se puede hacer y por qué;
- `Prueba:` con la ruta de la prueba, o `pendiente`.

## UPnP con el relay activado
Carpetas: src/relay/**, src/client/*relay*, src/client/conexion*, src/client/probar_desde_internet*, src/client/ui/hostear*, src/client/ui/programa*, src/client/prueba_en_curso*, src/server/servidor_red*, src/common/protocol/hostear*, src/common/protocol/caminos*, src/server/*directorio*, src/client/*directorio*, src/client/ui/explorar*, src/common/protocol/directorio*, src/common/protocol/ping_publico*, src/directory/**, src/server/anotaciones*, src/server/lista_*, src/server/servidor_lista*
Con el relay activado no se abre UPnP. Abrir UPnP con el relay activado hace que la conexión no ande (dato del dueño, 2026-11-17). Al hostear con relay, el camino es solo el relay; UPnP queda para cuando el relay está apagado. Vale para el servidor (con el relay prendido quita lo que había abierto) y para el botón de la prueba de afuera (no abre nada, ni un rato). Para el servidor, el relay marcado sin ningún relay en la lista cuenta como relay apagado y sí abre UPnP (decisión del dueño, 2026-11-27); el botón de la prueba de afuera, con el relay marcado, no abre nunca. Anotarse en un directorio, la comprobación y la prueba de puerto por el directorio no abren UPnP nunca.
Prueba: tests/prueba_servidor_red.cpp («UpnpConRelay69») y tests/prueba_hostear_red.cpp («PruebaAfueraSinUpnpConRelay69»), tests/prueba_servidor_lista.cpp («ConRelayPrendidoNoAbreUpnpPorAnotarse», «RelayMarcadoSinRelaysSeAnotaConSuIp»)

## Una ficha nunca apunta a una dirección que no es pública
Carpetas: src/common/protocol/directorio*, src/directory/**, src/server/*directorio*, src/client/*directorio*, src/client/lista_guardada*, src/client/*explorar*, src/client/ui/explorar*
El directorio nunca publica, ni devuelve en el 113, una IP de esta PC (127.x), privada, CGNAT (100.64/10) o de enlace local, ni un relay con un camino así. Una anotación que llega desde sus «direcciones propias» sale con la `direccion_publica` configurada, y si no hay ninguna configurada se niega. El programa no acepta una ficha, ni de la lista ni de la copia guardada, que apunte a esas direcciones (`es_ficha_publica_aceptable` con `ReglasDeEnlace{}`), y descarta las que salen al resolver un nombre. Ningún camino de una ficha (directo, relay por IP o relay por nombre) lleva un puerto menor a 1024. `ArmadoDeLista` y `leer_lista_guardada` se llaman siempre con `ReglasDeEnlace{}`, también cuando el directorio es el de esta PC (127.0.0.1:7702): el permiso de esta PC vale para llegar al directorio, nunca para las fichas que devuelve. El servidor tampoco contacta a un directorio cuyo nombre resuelve a una IP que no es pública (F11). Por qué: si no, el servidor de la PC del dueño sale publicado con 127.0.0.1, un directorio ajeno hace que los programas recorran la red de la casa de quien mira o le peguen al puerto de correo o web de un tercero.
Prueba: tests/prueba_directorio_fichas.cpp («FichaPublicaConIpPrivadaNoPasa», «FichaPublicaConRelayEnLoopbackNoPasa», «RelayPorNombreConPuertoBajoNoPasa»), tests/prueba_directorio_mensajes.cpp («AnotadoConIpPrivadaNoPasa»), tests/prueba_directorio_partes.cpp («ArmadoDeListaRechazaFichaConIpPrivada»), tests/prueba_directorio_libro_caminos.cpp («AnotacionDesdeLaPropiaRedUsaLaIpPublica», «DirectoCgnatEsFichaInvalida», «PrivadaQueNoEsDeLaCasaRehaceLasRedes», «RelayAjenoEnLoopbackNoPasa»), tests/prueba_directorio_resolutor.cpp («SoloPublicas»), tests/prueba_anotaciones_vuelta.cpp («NombreDeDirectorioQueDaIpPrivadaNoSeUsa»).

## La comprobación del directorio no abre un agujero en los topes
Carpetas: src/server/servidor_red*, src/server/proteccion*, src/server/*comprob*, src/server/*directorio*, src/common/protocol/relay*, src/common/protocol/ping_publico*, src/server/lista_tiempos*
El pedido de comprobación (0xB4, 66 B) no cuenta como falla solo si está dentro de su tope (6 por minuto por IP, IPv6 por /64) y trae la huella de un directorio en el que el servidor se está anotando. Pasado el tope, incompleto a los 5 s, con otra versión o con una huella ajena, no se firma y cuenta como falla, igual que cualquier saludo malo. Hay un tope total de 20 firmas por minuto. El lugar reservado del directorio de verdad también tiene tope por IP (6 por minuto); una IP de afuera con la huella del directorio va por el tope común (F1). Por qué: si no, cualquiera abre conexiones sin quedar bloqueado nunca y hace firmar a la HP sin parar.
Prueba: tests/prueba_ping_publico.cpp («PedidoDeComprobacionDe34BytesNoPasa»); tests/prueba_servidor_comprobacion.cpp («ComprobacionDentroDelTopeNoCuenta», «ComprobacionDeMasCuentaComoFalla», «ComprobacionConHuellaAjenaCuentaComoFalla», «ComprobacionSinAnotacionCuentaComoFalla»), tests/prueba_servidor_comprobacion_plazo.cpp («ComprobacionIncompletaCuentaComoFalla»), tests/prueba_respuesta_al_directorio.cpp («TopeTotalDeVeinteFirmas», «ElDirectorioTambienTieneTope», «DesdeEstaPcVaPorElReservado»).

## Lo que se contesta sin cifrar nunca es más grande que la pregunta
Carpetas: src/common/protocol/ping_publico*, src/server/servidor_red*, src/relay/voz*, src/relay/prueba*, src/directory/*prueba*, src/directory/directorio_vuelta*, src/server/lista_tiempos*
El pong público (18 B) es siempre más chico que el ping (48 B). La tabla de topes por IP tiene como mucho 4.096 entradas (IPv6 por /64), hay un tope total de 50 respuestas por segundo y no se contesta a un puerto de origen menor que 1024. El directorio usa solo el eco UDP de relay/prueba, en un puerto cualquiera, y no contesta nada más sin cifrar. Vale para lo que se contesta por UDP. La comprobación 0xB4 va por TCP y no cuenta (F8). Por qué: si no, el servidor, el relay o el directorio sirven para agrandar un ataque con direcciones falsas, o se quedan sin memoria en XP.
Prueba: tests/prueba_ping_publico.cpp («PongNuncaMasGrandeQuePing»); tests/prueba_servidor_ping_publico.cpp («PingPublicoContestaMasChico», «PingPublicoConTopeTotal», «PingDesdePuertoBajoNoContesta»), tests/prueba_lista_tiempos.cpp («TopePorIpNoPasaDeCuatroMilNoventaYSeis»).

## El directorio no hace trabajo grande sin tope por IP
Carpetas: src/directory/**
La lista entera (versión distinta de la que se tiene) se manda como mucho 2 veces cada 10 minutos por IP (IPv6 por /64), con un tope total de subida de 6 MiB por minuto. Una IP de anotación tiene como mucho 4 fichas (8 por /48) y un relay (huella y camino) 32; un relay tiene como mucho 4 pendientes de comprobar. Los reportes tienen tope de 5 por hora por IP y las consultas de 30. Pasado un tope, `negado` con los segundos de espera. En los primeros 360 s después de arrancar no manda la lista. Por qué: si no, unos pocos pedidos de 16 B tapan la subida de la casa del dueño, una sola IP llena la lista para todos, o un reinicio pisa las copias buenas con una lista vacía.
Prueba: tests/prueba_directorio_topes_lista.cpp («ListaEnteraConTopePorIp», «ListaConTopeTotalDeSubida»), tests/prueba_directorio_topes_fichas.cpp («CincoFichasDesdeUnaIpNoPasan», «NueveFichasDesdeUnaRedNoPasan», «TreintaYTresPorUnRelayNoPasan», «CincoPendientesPorRelayNoPasan»), tests/prueba_directorio_consultas_lista.cpp («RecienArrancadoNoMandaLista», «ListaTerceraVezEsDemasiadoRapido»); reportes y consultas: 7.5 (pendiente).

## La prueba de trabajo no frena la voz
Carpetas: src/server/*directorio*, src/server/servidor*, src/client/*directorio*, src/directory/libro.*, src/directory/anotar_ficha*, src/directory/mandar_lista*, src/server/anotaciones*, src/server/consulta_al_directorio*, src/server/prueba_en_segundo_plano*
El servidor y el programa aceptan dificultad ≤ 20; si piden más, no se anotan o no piden en ese directorio y lo muestran. El servidor hace como mucho una prueba por directorio por hora. Los dos la calculan en un hilo con THREAD_PRIORITY_IDLE, nunca en el hilo de red, de la voz ni de la pantalla. El directorio nunca pide más de 20 ni la pide en los primeros 360 s; no la pide para renovar una ficha anotada ni para una lista sin cambios (117 antes de mirarla). Por qué: si no, un directorio ajeno deja sin voz a la HP de un núcleo. Cancelar no espera al hilo: el hilo termina solo al final de su tanda (F13).
Prueba: tests/prueba_directorio_libro_comprobar.cpp («DificultadNuncaPasaDeVeinte»), tests/prueba_directorio_libro.cpp («DificultadCeroAlArrancar»), tests/prueba_directorio_libro_anotar.cpp («RenovacionPendienteSinPrueba»), tests/prueba_directorio_consultas_lista.cpp («SinCambiosNoPidePruebaDeTrabajo»); tests/prueba_consulta_al_directorio_leer.cpp («PruebaDeTrabajoConTopeDeDificultad», «DificultadMayorQueVeinteNoSeCalcula»), tests/prueba_en_segundo_plano.cpp («PruebaEnSegundoPlanoCancelaRapido», «CancelarNoEsperaLaTanda», «DestruirMientrasCalculaNoRompe»), tests/prueba_anotaciones_reglas.cpp («RenovacionSinPruebaYUnaPorHora»).

## Una ficha por relay nunca lleva IP
Carpetas: src/common/protocol/directorio*, src/directory/**, src/server/*directorio*, src/server/lista_*, src/server/servidor_lista*, src/server/anotaciones*
Con el relay en uso (`usar_relay && !relays.empty()`, la misma regla que decide UPnP en servidor_red.cpp:18), la ficha anotada lleva solo el relay, sin puerto, y la ficha publicada no lleva `Direccion`. La lectura rechaza las dos cosas juntas. El relay de la ficha va sin nombre. El servidor arma la ficha por relay solo cuando el puente quedó anotado en un relay de su lista; mientras tanto no manda ficha, y si había mandado una con IP, la da de baja. Por qué: si no, se publica la IP que el relay esconde.
Prueba: tests/prueba_directorio_fichas.cpp («FichaAnotadaConPuertoYRelayNoPasa», «FichaPublicaPorRelayNoLlevaIp»), tests/prueba_directorio_libro_caminos.cpp («FichaPorRelaySinIpEnLaPublica»), tests/prueba_lista_publica.cpp («ConRelayEnUsoFichaSinPuerto», «RelayEnUsoSinAnotarNoArmaFicha»), tests/prueba_servidor_lista.cpp («ConRelayPrendidoSinAnotarNoMandaLaIp»), tests/prueba_anotaciones_reglas.cpp («SinFichaYConMandadaTocaBaja»).

## Mirar la lista no muestra la IP a los servidores
Carpetas: src/client/*explorar*, src/client/ui/explorar*, src/client/*ping*, src/client/*libreta*, src/client/*nodo*
Explorar contacta como mucho 3 nodos, y solo mientras está abierto; primero los directorios agregados y los Guardados, después el resto de la libreta. Nunca contacta a un servidor por estar en la lista: el ping directo se manda solo al servidor que la persona eligió (al abrir su detalle), y en la lista se ve «—». Los que van por relay sí se miden, porque el ping va al relay, pero solo si ese relay está en la lista de relays conocidos del programa (misma huella, mismo tipo de camino y misma dirección); uno que trae la ficha y el programa no conoce no se contacta y se ve «—» (servidor trucho, falla 4, 2026-12-14). Por qué: cada nodo contactado ve la IP de quien mira; con un tope chico y solo con Explorar abierto, un nodo no junta la IP de todos los que miran, y anotar un servidor en la lista no sirve para juntarlas (decisiones del dueño, 2026-11-27 y 2026-12-14).
Prueba: tests/prueba_explorar_publicos_hilo.cpp («ExplorarSinElegirNoMandaPings»), tests/prueba_trucho_relay_conocido.cpp («RelayDesconocidoDeLaFichaNoSeContacta», «RelayConLaMismaHuellaEnOtraDireccionNoSeContacta», «RelaysVisiblesDesconocidosNoSeContactan»); pendiente «ExplorarContactaComoMuchoTresNodos».

## El directorio nunca enlaza UPnP
Carpetas: src/directory/main*, src/directory/arranque*, src/relay/main*, src/relay/arranque*, src/server/firewall*, CMakeLists.txt
Ni ventrik_directorio.exe ni ventrik_relay.exe enlazan miniupnpc, y nada del directorio pide abrir un puerto en el módem. Anotarse, la comprobación y la prueba de puerto por el directorio no abren UPnP nunca. El --firewall del directorio pone solo la regla TCP de su puerto, sin UDP. Por qué: con el relay prendido, abrir UPnP deja la conexión sin andar (dato del dueño, 2026-11-17), y el directorio corre al lado del relay en la PC del dueño; una regla UDP que nadie usa es un agujero de más.
Prueba: tests/prueba_relay_sin_upnp.cpp («RelayNoEnlazaUpnp»), tests/prueba_directorio_exe.cpp («DirectorioNoEnlazaUpnp»), tests/prueba_firewall_sin_udp.cpp («DirectorioSinReglaUdp»).

## La comprobación del directorio tiene tope
Carpetas: src/directory/comprob*, src/directory/libro_comprobar*, src/directory/directorio_comprobar*, src/directory/resolutor*
El directorio abre como mucho 32 comprobaciones a la vez. A un mismo destino (IPv6 por /64), 4 a la vez y una conexión nueva por segundo. A un mismo relay, en cada clase (fichas que nunca pasaron, fichas que pasaron alguna vez), cortes del último minuto más abiertas menos que 1: como mucho 2 cortes por minuto por relay. Los relays propios están todos en 127.x: ahí el destino es IP y puerto, así que un relay propio mudo no frena las comprobaciones de los otros. Cada una tiene 10 s y lee como mucho 75 B. Nunca comprueba al mismo servidor más de una vez por minuto, y la espera crece con las fallas (60 s, 120 s y fuera si nunca pasó; 1, 2, 4, 8 y 10 min si ya pasó). En 7.1 el resolutor guarda solo IPv4 públicas. Por qué: si no, anotar fichas falsas hace que el directorio le pegue a un tercero o a toda una red IPv6, o el relay bloquea al directorio (cuenta cada puente fallido como falla y bloquea a las 5 en un minuto).
Prueba: tests/prueba_directorio_comprobar_topes.cpp («UnaAbiertaPorClasePorRelay», «RelaysPropiosEnOtroPuertoNoCompartenTope», «UnaConexionPorSegundoPorDestino», «CuatroALaVezPorDestino»), tests/prueba_directorio_comprobar.cpp («TopeDeCortesPorRelay», «RelayPropioUnCortePorMinuto», «PlazoDeDiezSegundos», «RespuestaDeMasDe75Corta»), tests/prueba_directorio_libro_comprobar.cpp («EsperaCreceConLasFallas»), tests/prueba_directorio_resolutor.cpp («SoloIpv4EnEstePaso»).

## Lo de esta casa se comprueba por adentro
Carpetas: src/directory/libro_caminos*, src/directory/libro_anotar*, src/directory/directorio_comprobar*, src/directory/directorio.cpp
Una anotación desde las «direcciones propias» se publica con la direccion_publica y se comprueba en la IP de donde vino (127.0.0.1 o la de la red de la casa), nunca en la IP pública; se lista aunque el módem no deje entrar desde afuera (eso se mira con «Probar desde internet» desde el celular, decisión del dueño, 2026-11-28). Un relay dado con --relay es de esta PC: se publica con su enlace configurado y se comprueba por 127.0.0.1. Dos servidores de la casa no salen con el mismo puerto: la misma PC reemplaza al viejo, otra PC recibe no_permitido 600 s. Un relay cuyo camino es la IP pública de la casa y no está en --relay recibe no_permitido 600 s (si va por nombre, falla la comprobación). Una IP privada que no está en las redes propias recibe no_permitido 60 s y las redes se vuelven a leer (como mucho una vez por minuto, y además una vez por día). Por qué: el módem de la casa no deja entrar desde adentro a la IP pública; comprobar por ahí deja afuera a todos los servidores de la casa, y dos fichas con la misma dirección y puerto mandan a la gente al servidor equivocado.
Prueba: tests/prueba_directorio_libro_caminos.cpp («AnotacionDesdeLaPropiaRedUsaLaIpPublica», «RelayPropioSeCompruebaPorAdentro», «PrivadaQueNoEsDeLaCasaRehaceLasRedes», «RelayDeLaCasaSinOpcionNoPermitido»), tests/prueba_directorio_libro_anotar.cpp («DosDeLaCasaConElMismoPuertoNoPasan», «MismaPcMismoPuertoReemplaza»), tests/prueba_directorio_programa.cpp («RedesPropiasSeRehacen»).

## El directorio duerme sin trabajo
Carpetas: src/directory/directorio*, src/directory/resolutor*, src/directory/comprob*, src/directory/libro_comprobar*, src/directory/libro_vencer*
El hilo de red duerme hasta el próximo plazo real (vencimiento, comprobación, límite de una consulta, prueba de puerto, tanda de nombres, limpieza diaria); no hay despertar fijo. El despertador va en lectura y se vacía; la escucha no se arma mientras el aceptar está en pausa; un socket de comprobación va a escritura solo si le falta conectar o mandar; una ficha que se está comprobando no cuenta como plazo; toda ficha que sale de por_comprobar termina en esperar, comprobada o empezar. El hilo de nombres espera sin plazo. Una vuelta sin trabajo dura lo que dice el plazo. Por qué: corre todo el día en la PC del dueño, al lado de su servidor y su voz.
Prueba: tests/prueba_directorio_programa.cpp («DirectorioDuermeSinTrabajo»), tests/prueba_directorio_correr.cpp («VueltaSinTrabajoNoVuelveEnseguida»), tests/prueba_directorio_comprobar.cpp («ComprobacionEsperandoRespuestaNoPideEscribir»), tests/prueba_directorio_libro_vencer.cpp («ComprobandoNoDespiertaLaVuelta»).

## Una lista que sale no tapa la salida
Carpetas: src/directory/mandar_lista*, src/directory/libro_foto*, src/directory/directorio_vuelta*, src/relay/consulta*
La lista se arma como mucho una vez por minuto, solo si cambió, y se comparte con todos. Se manda de a partes ya armadas: se agrega una parte solo si lo que espera salir es menos de kMaximoBytesParte (60 KiB), así que por conexión esperan como mucho ~120 KiB, lejos de los 256 KiB de corte. Después de cada avance de una consulta con lista se mete la parte que sigue. Una lista que no avanza en 15 s se corta, y cada tarea tiene 60 s. Por qué: si no, unos pocos pedidos llenan la memoria (XP) y la subida de la casa, o una lista queda trabada a mitad de camino.
Prueba: tests/prueba_directorio_consultas_lista.cpp («ListaSePartePorPartes»), tests/prueba_directorio_libro_foto.cpp («FotoNoSeRehaceAntesDeSesenta»), tests/prueba_directorio_vuelta_comprobar.cpp («ListaDeVariasPartesLlegaEntera», «ListaQueNoAvanzaSeCorta»).

## Un nombre imitado no bloquea al original
Carpetas: src/directory/base_directorio*, src/directory/anotar_ficha*, src/common/plegado*
Si la fila guardada mezcla letras de dos o más alfabetos (latín, griego, cirílico) y llega uno igual escrito en un solo alfabeto, entra el nuevo, la fila pasa a él cuando se confirma, y el imitador sale con imita_a_otro en su próxima renovación. Un nombre escrito entero en un solo alfabeto, aunque no sea latín, nunca es imitador. Una fila de otra huella nunca se pisa en otro caso, salvo que tenga más de 30 días. Por qué: si no, quien anota primero una imitación deja afuera al servidor verdadero, o uno en latín desplaza a un nombre legítimo en cirílico.
Prueba: tests/prueba_directorio_nombres_revisar.cpp («ImitacionNoBloqueaAlOriginal», «NombreCirilicoNoLoDesplazaUnoLatino»), tests/prueba_directorio_nombres_guardar.cpp («ImitadorConfirmadoNoPisaAlOriginal»), tests/prueba_plegado_alfabetos.cpp («MezclaLatinYCirilico», «SoloCirilicoNoMezcla»).

## Las fichas falsas no tapan a un relay
Carpetas: src/directory/topes*, src/directory/libro_comprobar*, src/directory/comprob*, src/directory/directorio_comprobar*
Una IP de anotación tiene como mucho 1 ficha pendiente por relay, y un relay 4. Los topes por relay se cuentan por huella y camino del relay (IP por /64, o el nombre), sin el puerto. Una pendiente por relay que falla su primera comprobación sale, cuenta como falla y esa IP no anota otra pendiente en 600 s (salvo las direcciones propias). Cada falla de una ficha que nunca pasó cuenta como falla. El cupo de cortes de cada relay guarda lugar para las fichas que ya pasaron una comprobación. Por qué: si no, una sola IP sin prueba de trabajo deja sin listar a todos los servidores del relay del dueño, o un «relay» falso con la huella de uno verdadero le gasta su tope.
Prueba: tests/prueba_directorio_topes_fichas.cpp («DosPendientesPorRelayDesdeUnaIpNoPasan», «TopePorRelayCuentaLaIpDelCamino»), tests/prueba_directorio_libro_comprobar.cpp («PendientePorRelayQueFallaSaleALaPrimera», «IpConPendienteSacadaEsperaDiezMinutos»), tests/prueba_directorio_comprobar.cpp («CortesDeFalsasNoFrenanALasListadas»).

## Las pendientes no llenan el directorio
Carpetas: src/directory/topes*, src/directory/libro.*, src/directory/libro_anotar*, src/directory/libro_comprobar*
«Lleno» y la dificultad de la prueba de trabajo se calculan solo con las fichas que pasaron una comprobación alguna vez. Las pendientes tienen su propio tope (200 fichas, 128 KiB) y, pasado, reciben demasiado_rapido 60 s. Una pendiente que pasa cuando ya no hay lugar sale del libro. Por qué: si no, fichas que nunca responden dejan afuera a los servidores nuevos y obligan a la HP a calcular pruebas de trabajo.
Prueba: tests/prueba_directorio_libro_comprobar.cpp («PendientesNoSubenLaDificultad», «AlPasarSinLugarSale»), tests/prueba_directorio_topes_fichas.cpp («PendientesConTopePropio»).

## El nombre de esta casa no espera en la cola
Carpetas: src/directory/resolutor*, src/directory/directorio.cpp, src/directory/directorio_comprobar*, src/directory/libro_comprobar*
El nombre de --direccion queda fijado en el resolutor: se resuelve antes que cualquier otro, nunca se borra de lo guardado y no cuenta para el tope de 64 de la cola. Una IP de anotación tiene como mucho 1 nombre esperando. Una ficha cuyo nombre no salió en 30 s cuenta como falla. Por qué: si no, fichas con nombres lentos llenan la cola y dejan a los servidores de la casa sin poder anotarse.
Prueba: tests/prueba_directorio_resolutor.cpp («NombreFijadoSeResuelveConLaColaLlena», «UnNombreEnColaPorIp»), tests/prueba_directorio_libro_comprobar.cpp («NombreQueNoSaleEnTreintaSegundosFalla»).

## Una ficha por relay no depende de la IP de donde se anota
Carpetas: src/directory/libro.*, src/directory/libro_anotar*, src/directory/topes*
Con la misma huella y el mismo relay (huella y camino), la renovación desde otra IP sigue siendo renovación: no pide prueba de trabajo, no vuelve a pendiente y no sale de la lista; solo se mueven sus topes a la IP nueva. Una ficha directa desde otra IP es otro camino y vuelve a empezar. Por qué: detrás de un CGNAT o de la zona Wi-Fi del celular la IP cambia sola, y el servidor entraría y saldría de la lista todo el tiempo.
Prueba: tests/prueba_directorio_libro_anotar.cpp («RelayDesdeOtraIpEsRenovacion», «DirectaDesdeOtraIpVuelveAPendiente»), tests/prueba_directorio_libro_comprobar.cpp («RelayListadaDesdeOtraIpSigueListada»), tests/prueba_directorio_topes_fichas.cpp («MoverAUnaIpLlenaNoPasa»).

## Las renovaciones siempre tienen lugar
Carpetas: src/directory/topes_lista*, src/directory/directorio_aceptar*, src/directory/directorio_vuelta*, src/directory/mandar_lista*
De las 256 conexiones, 64 son solo para las IPs que tienen una ficha anotada. Las conexiones tienen tope por IP (4, IPv6 por /64) y por /24 en IPv4 o /48 en IPv6 (16). Como mucho 32 listas salen a la vez; la siguiente recibe demasiado_rapido 10 s. Una lista que no avanza en 15 s se corta. Una conexión sin lugar se acepta y se cierra enseguida. Por qué: si no, unas pocas IPs que leen despacio ocupan todo y los servidores verdaderos vencen.
Prueba: tests/prueba_directorio_topes_lista.cpp («ConsultasConTopePorBloque», «ReservaParaIpsConFicha», «ListasALaVezConTope»), tests/prueba_directorio_aceptar.cpp («AceptarSinFichaNoUsaLaReserva»), tests/prueba_directorio_vuelta.cpp («RenovacionEntraConLasConsultasLlenas»), tests/prueba_directorio_vuelta_comprobar.cpp («ListaQueNoAvanzaSeCorta»).

## Los nombres guardados no se pueden barrer
Carpetas: src/directory/base_directorio*, src/directory/libro_comprobar*, src/directory/directorio_tareas*
Cada huella tiene como mucho una fila de nombre y la cambia como mucho una vez por día. Una IP guarda como mucho 8 nombres nuevos por día. Con la tabla llena (10.000) no se borra ninguna fila de menos de 30 días: el nombre nuevo no se guarda y se avisa error_base. Lo que espera para guardarse tiene tope de 2.000 y se descarta si la base falla. Por qué: si no, un servidor que cambia de nombre sin parar borra los nombres de todos y después se queda con ellos, o llena la memoria.
Prueba: tests/prueba_directorio_nombres_guardar.cpp («UnaFilaPorHuella», «TablaLlenaNoBorraNombresRecientes»), tests/prueba_directorio_libro_comprobar.cpp («NombreNuevoUnaVezPorDia», «OchoNombresNuevosPorIpPorDia»), tests/prueba_directorio_tareas.cpp («NombresPorGuardarConTope»), tests/prueba_directorio_base_indice.cpp («BaseTieneIndicePorHuella»).

## Las fallas desde las direcciones propias no bloquean
Carpetas: src/directory/consultas*, src/directory/anotar_ficha*, src/directory/directorio_vuelta*, src/directory/directorio_comprobar*, src/directory/libro_comprobar*
Toda falla (firma mala, TLS malo, pendiente que no responde) pasa por contar_falla, que no cuenta las direcciones propias (127.x y las redes de esta PC); a esas tampoco se les pone el castigo de 600 s. Al relay de esta PC el directorio le corta como mucho 1 puente por minuto por clase, hasta que en 7.4 el relay deje de contar las fallas de sus direcciones propias. Por qué: si no, unas pocas fallas de la propia PC dejan al programa y al servidor del dueño sin entrada local por varios minutos.
Prueba: tests/prueba_directorio_consultas.cpp («FallasDesdeLaPropiaRedNoBloquean»), tests/prueba_directorio_comprobar.cpp («RelayPropioUnCortePorMinuto»).

## Un resultado viejo no vale para una ficha nueva
Carpetas: src/directory/libro*, src/directory/comprobaciones*, src/directory/directorio_comprobar*
Cada ficha nueva lleva un número de vuelta que viaja con su comprobación, y el resultado se aplica con `Libro::comprobada_de`: si la ficha de esa huella ya es otra (vuelta distinta), el resultado se ignora. Un relay que cambia de dirección o de puerto, aunque sea la misma huella, es un camino nuevo y se vuelve a comprobar. Por qué: si no, se anota una ficha buena, se cambia por una que apunta a otra persona mientras se comprueba, y la nueva entra a la lista sin comprobarse; los programas que miran la lista le mandan pings a esa persona (revisión del 7.1).
Prueba: tests/prueba_directorio_rev_1.cpp («ResultadoViejoNoListaLaFichaNueva», «FalloViejoNoSacaLaFichaNueva»), tests/prueba_directorio_rev_3.cpp («RelayQueCambiaDePuertoSeVuelveAComprobar», «RelayPorNombreQueCambiaDePuertoSeVuelveAComprobar»).

## Los topes valen también al renovar
Carpetas: src/directory/libro_anotar*, src/directory/topes_fichas*, src/directory/mandar_lista*
Una renovación que agranda la ficha respeta el tope de bytes de las listadas y de las pendientes; renovar desde otra IP respeta el tope de pendientes por relay y por IP. El cupo de listas de una IP se gasta solo si hay lugar para mandarle la lista. Una comprobación que pasa pero no entra porque el directorio está lleno no le cuenta una falla al servidor. Por qué: si no, una ficha que crece pasa 1 MiB, la lista se congela (y queda vacía al reiniciar), o un cliente común pierde su cupo sin recibir nada (revisión del 7.1).
Prueba: tests/prueba_directorio_rev_2.cpp («RenovacionQueCreceNoPasaElTopeDeBytes», «RenovacionPendienteQueCreceNoPasaElTopeDeBytes»), tests/prueba_directorio_rev_8.cpp («RenovarDesdeOtraIpNoPasaElTopeDePendientesPorRelayEIp»), tests/prueba_directorio_rev_7.cpp («ListaSinLugarNoGastaElCupoDeLaIp»), tests/prueba_directorio_rev_6.cpp («PendienteHonestaSacadaPorLlenoNoCuentaComoFalla»).

## Un DNS que falla no deja a la casa sin IP
Carpetas: src/directory/resolutor*, src/directory/directorio.cpp
Una resolución que vuelve vacía no borra la última IP buena de un nombre, y la IP pública de la casa todavía vacía cuenta como «esperando» (10 s), nunca como «no hay». Por qué: si no, un corte de DNS deja a los servidores del dueño con «no permitido» 600 s y fuera de la lista (revisión del 7.1).
Prueba: tests/prueba_directorio_rev_4.cpp («FallaDeDnsConservaLaUltimaIpBuena», «NombreDeLaCasaQueNoResuelveCuentaComoEsperando»).

## Con el directorio caído el servidor anda igual
Carpetas: src/server/anotaciones*, src/server/consulta_al_directorio*, src/server/servidor_lista*, src/server/lista_*, src/server/prueba_en_segundo_plano*
La anotación va en la vuelta de red, sin esperar en ningún paso: conectar, cifrar y leer no bloquean, hay una sola consulta a la vez y cada una tiene plazo (10 s para conectar, 70 s en total). Si el directorio no contesta, se espera 1, 2, 4, 8, 16 y 30 minutos. Nada de la voz, el chat ni las conexiones depende de la lista. Por qué: si no, un directorio caído o lento deja sin voz a todos.
Prueba: tests/prueba_servidor_lista.cpp («DirectorioApagadoElServidorAndaIgual»), tests/prueba_anotaciones_reglas.cpp («SinRespuestaEsperaCadaVezMas»), tests/prueba_consulta_al_directorio.cpp («ConsultaVenceALosSetentaSegundos»).

## Solo los directorios elegidos
Carpetas: src/server/lista_*, src/server/anotaciones*, src/client/ui/hostear*, src/server/*nodo*, src/server/*publicar*
El servidor con «Aparecer en la lista pública» publica su ficha en la red de nodos (sin Oficial): con el relay en uso, por el relay; si no, directo a unos pocos nodos de su libreta. Además se anota en los directorios que el dueño agregó a mano, cada uno después de ver su huella y el aviso «Este directorio va a ver la IP de tu PC» (con el relay en uso, también a ellos les llega por el relay). Ningún directorio se agrega solo: ni desde la lista, ni desde un enlace de invitación, ni desde un enlace de entrada, ni desde otro directorio o nodo. Un directorio que se quita recibe la baja. Por qué: con el relay prendido la ficha no lleva la IP, pero quien recibe una conexión directa la ve. Agregar un directorio tiene que ser una decisión del dueño (orden del dueño).
Prueba: tests/prueba_lista_publica.cpp («DirectoriosSoloLosElegidos»), tests/prueba_hostear_lista_directorios.cpp («AgregarDirectorioPideConfirmarConAviso»), tests/prueba_anotaciones_estado.cpp («QuitarConFichaMandadaDaDeBaja»).

## La ficha cambiada se reanota como mucho una vez por minuto
Carpetas: src/server/anotaciones*, src/server/lista_*, src/server/servidor_lista*
La ficha se rearma cada 60 s. Si cambió (personas, canales o textos), se reanota en el mínimo entre la próxima renovación y el último intento más 60 s, y solo si la última vez quedó listada o pendiente. Si no, se respeta la espera. La renovación va entre 60 y 300 s y nunca pide prueba de trabajo. Por qué: si no, un servidor con gente entrando y saliendo martilla al directorio y gasta la HP.
Prueba: tests/prueba_anotaciones_reglas.cpp («CambioDeFichaComoMuchoUnaVezPorMinuto», «RenovacionSinPruebaYUnaPorHora»).

## El nombre de fábrica no se anota
Carpetas: src/server/lista_*, src/client/ui/hostear*
Con el nombre de fábrica, la casilla de la lista pública queda apagada con su explicación y el servidor no arma la ficha, aunque la configuración guardada diga que aparezca. Por qué: el directorio lo niega igual (motivo 8), y así no se gastan intentos ni se llena la lista de «Servidor de …».
Prueba: tests/prueba_lista_publica.cpp («NombreDeFabricaNoArmaFicha»), tests/prueba_servidor_lista.cpp («NombreDeFabricaNoSeAnota»), tests/prueba_pantallas_lista.cpp («NombreDeFabricaApagaLaCasilla»).

## Nadie de afuera agota las firmas del directorio de verdad
Carpetas: src/server/respuesta_al_directorio*, src/server/anotaciones*, src/server/lista_*, src/server/servidor_red*
El servidor firma una comprobación 0xB4 solo para la huella de un directorio con consulta en curso o contactado hace 10 minutos o menos. Si la pide desde la IP que el servidor contactó (o 127.0.0.1, por un relay propio), usa un lugar reservado con su propio tope, que lo de afuera no gasta. Las demás van por el tope común de 20 por minuto. Por qué: cualquiera que conozca la huella del directorio podía agotar las 20 firmas por minuto y el servidor nunca quedaba listado (F1 del filtro de 7.2).
Prueba: tests/prueba_respuesta_al_directorio.cpp («ComprobacionDelDirectorioPasaConElTopeGlobalAgotado», «SinActivosNoSeFirma», «OtraIpConLaHuellaDelDirectorioVaPorElTopeComun»), tests/prueba_anotaciones_estado.cpp («SinAnotacionPendienteNoSeFirma»), tests/prueba_servidor_comprobacion.cpp («ComprobacionSinAnotacionCuentaComoFalla»).

## Un nombre que solo cambia O por 0 se rechaza como imitación
Carpetas: src/common/plegado*, src/directory/base_directorio_nombres*, src/directory/base_directorio_guardar*
Al plegar, el cero (también los ceros matemáticos U+1D7CE a U+1D7F6) cuenta como la letra O y la L como la I («Sala Oflcial» imita a «Sala Oficial»); ningún otro número cambia. «Sala 0ficial» contra un «Sala Oficial» guardado de otra huella da `imita_a_otro`. Si lo guardado tiene un cero «disfrazado» (un 0 sin números al lado) y el que llega lo escribe con O, gana el de la O, también al guardar (`guardar_nombres`). Un nombre con ceros entre números («Clan 2000», «Sala 10») no se lo gana nadie que los escriba con O. Por qué: si no, cualquiera se hace pasar por un servidor conocido cambiando una O por un cero, o al revés le roba el nombre a «Clan 2000» (decisión P9 del dueño, filtro 7.7 F8 y G2).
Prueba: tests/prueba_directorio_nombres_cero.cpp («CeroPorOEsImitacion», «LaOLetraLeGanaAlCero», «NumeroConCerosNoSeLoGanaLaO», «LaOLetraSeQuedaConLaFilaDelCero», «CeroSueltoNoLeGanaAlNumeroConCeros», «CeroMatematicoEsImitacion»), tests/prueba_plegado.cpp («PlegadoNumerosPorLetrasSeParecen», «PlegadoElePorIEsImitacion»).

## Reinstalar en la misma PC no deja dos fichas ni deja colarse a otra
Carpetas: src/directory/libro_anotar*, src/directory/libro_comprobar*, src/directory/libro.*
Una anotación propia directa con la misma dirección y puerto y otra huella, desde el mismo origen, no saca a la ficha listada: espera su comprobación. Recién cuando la nueva pasa la comprobación sale la vieja, en el mismo paso y antes del control de llenado. Si la nueva falla o vence, la vieja queda como estaba. Con otro origen sigue `no_permitido 600`, también si la vieja venció mientras la nueva esperaba. `propias_` se pisa solo si está vacío o apunta a una huella que ya no existe. Por qué: si no, reinstalar Ventrik deja la sala fuera de la lista hasta comprobar, o una segunda PC de la misma casa se queda con el lugar (filtro 7.7 F1 y G3).
Prueba: tests/prueba_directorio_libro_reemplazo.cpp («MismaCasaOtraHuellaNoSacaLaListadaAntesDeComprobar», «ViejaVenceYOtraPcNoSeCuela», «TerceraHuellaReemplazaALaQueQuedo», «ReemplazoConDirectorioLlenoPasa», «NuevaPasaYLaViejaSaleEnElMismoPaso»), tests/prueba_directorio_libro_anotar.cpp («MismaPcMismoPuertoReemplaza»).

## Con el directorio lleno, una conexión que no saludó en 2 s le cede el lugar a una nueva
Carpetas: src/directory/directorio_aceptar*, src/directory/topes_*, src/directory/opciones_directorio*, src/relay/consulta*
Si una conexión nueva no tiene lugar, `TopesDeConsultas::falta` dice qué tope falta, en el mismo orden que `entrar`. Con el tope por IP o por /24 lleno no se echa a nadie. Sin ficha solo se puede echar a una consulta común; con ficha, primero a una común y, si no hay, a una reservada. Solo se cierran consultas que no saludaron, no están cortadas y llevan al menos `cede_sin_saludo` (2 s) desde que entraron. Entre ellas, primero la que no mandó ningún byte y después la más vieja. Se cierra una sola por conexión nueva, con `cerrar_consulta`, sin contar falla en la protección. Ceder no sube ni baja los contadores de IP y /24 más que el `salir` y el `entrar` normales. Una consulta que saludó nunca se cede. Por qué: si no, conexiones a medias desde 256 redes dejan el directorio sin lugar para nadie, o un atacante echa a los que ya saludaron (filtro 7.7 F9 y G1).
Prueba: tests/prueba_directorio_aceptar_ceder.cpp («LlenoSinSaludoCedeElLugar», «LlenoConSaludoNoCede», «ComunesLlenasSinSaludoCedenAUnaSinFicha», «SinFichaNoEchaAUnaReservada», «TopePorIpLlenoNoEchaANadie», «CederNoCuentaFalla», «PrimeroCedeLaQueNoMandoNada»), tests/prueba_topes_directorio_falta.cpp («FaltaDiceQueTopeFalta», «FaltaMiraPrimeroLaIpYElBloque», «FaltaNoCambiaLosContadores»).

## Las pruebas solo contactan 127.x
Carpetas: tests/main.cpp, src/common/protocol/lista_del_servidor*, src/client/*libreta*, src/common/protocol/libreta*, src/server/*nodo*, src/common/*conectar*
En `ventrik_pruebas` la libreta de nodos arranca vacía, sin puertas de fábrica, y toda conexión a una dirección que no sea 127.x falla antes de salir (no hay Oficial que ocultar: se sacó). Por qué: con el directorio oficial, las pruebas mandaban reportes de verdad a su buzón (paso 7.6); con la red repartida, una prueba podría publicar fichas o reportes en nodos ajenos.
Prueba: pendiente «PruebasSoloContactan127».

## Con el relay en uso el servidor nunca es nodo
Carpetas: src/server/*nodo*, src/server/servidor_red*, src/server/lista_*, src/server/servidor_lista*, src/common/protocol/libreta*, src/common/protocol/*nodo*
Con el relay en uso (`usar_relay && !relays.empty()`, la misma regla que UPnP) el servidor no es nodo: no atiende el saludo de nodo, no guarda ni pasa la lista y nunca se da a sí mismo al armar una libreta para otro. El relay marcado sin ningún relay en la lista cuenta como apagado: ahí sí puede ser nodo. Por qué: un nodo se alcanza directo, así que mostraría la IP que el relay esconde (decisión del dueño, 2026-12-14).
Prueba: tests/prueba_soy_nodo.cpp («SoyNodoServidorPorRelayNoEsNodo», «SoyNodoRelayMarcadoSinRelaysEsNodoComoApagado»).

## Con el relay en uso la ficha va por el relay
Carpetas: src/server/*nodo*, src/server/*publicar*, src/server/anotaciones*, src/server/lista_*, src/server/servidor_lista*, src/relay/**
Con el relay en uso la ficha nunca sale por una conexión directa del servidor a un nodo de la libreta ni a un directorio: la entrega el relay. Por qué: si no, cada nodo que recibe la ficha ve la IP del servidor aunque la ficha no la lleve (decisión del dueño, 2026-12-14).
Prueba: tests/prueba_servidor_nodo.cpp («ServidorNodoConRelayNoConectaDirectoANodosDeLaLibreta»).

## Lo que entra por libreta, cajón o enlace de entrada tiene que ser público
Carpetas: src/common/protocol/libreta*, src/common/protocol/*cajon*, src/common/protocol/*enlace_de_entrada*, src/client/*libreta*, src/server/*nodo*, src/directory/**
Todo nodo o ficha que llega por la libreta, por un cajón o por un enlace de entrada pasa `es_ficha_publica_aceptable` con `ReglasDeEnlace{}` antes de guardarse o pasarse. Un nodo de la red local (hallado por la búsqueda local) se puede usar, pero nunca se pasa a otros. Por qué: si no, un nodo hace que los demás recorran la red de la casa de quien pregunta, o la red local de uno se filtra a todos.
Prueba: tests/prueba_lista_de_nodo.cpp («ListaDeNodoCajonConFichaPrivadaNoPasa»); pendiente «LibretaNoAceptaNiPasaNodoPrivado», «NodoDeLaRedLocalNoSeComparte».

## En los cajones los topes cuentan por la dirección de la ficha
Carpetas: src/server/*nodo*, src/common/protocol/*cajon*, src/directory/**
Al recibir fichas por un cajón, los topes por IP y por red se cuentan por la dirección que lleva la ficha (o su relay), no por el nodo que la pasa. Por qué: si no, un nodo trae mil fichas de una sola red y se saltea el tope que tendría anotándolas directo.
Prueba: tests/prueba_lista_de_nodo.cpp («ListaDeNodoMilFichasDeUnaRedPorCajonChocanConElTope»).

## Por cajón solo viaja una ficha comprobada
Carpetas: src/server/*nodo*, src/common/protocol/*cajon*, src/directory/**
Un nodo pasa por cajón solo las fichas que él mismo comprobó (alcance y firma). Una ficha comprobada no se vuelve a comprobar antes de su renovación. Una que falló no se pasa. Por qué: si no, una ficha falsa se reparte sola por toda la red, o las comprobaciones repetidas se usan para martillar a un servidor.
Prueba: tests/prueba_lista_de_nodo_cajones.cpp («CajonesDeNodoFichaQueFallaNoSePasaPorCajon»).

## La prueba de alcance va solo a quien pregunta
Carpetas: src/server/*nodo*, src/server/*comprob*, src/directory/**, src/common/protocol/ping_publico*
Un nodo prueba alcance solo hacia la IP de donde vino el pedido, o hacia la dirección firmada de una ficha que le llegó por cajón (como mucho una vez por IP de destino cada 30 minutos; decisión del dueño, 2026-12-14), y siempre solo a un puerto 1024 o mayor. Por qué: si no, cualquiera usa los nodos para pegarle a una IP o a un puerto de correo o web de un tercero.
Prueba: tests/prueba_lista_de_nodo_comprobar.cpp («ComprobarListaDeNodoComprobacionPorCajonUnaVezCada30MinPorIp»); pendiente «PruebaDeAlcanceSoloALaIpQuePregunta».

## Un servidor es nodo solo con alcance sostenido
Carpetas: src/server/*nodo*, src/common/protocol/libreta*, src/client/*libreta*, src/directory/**
Un servidor se toma como nodo solo si dos nodos de redes distintas comprobaron que se alcanza directo, en momentos separados. Un nodo nunca juzga ni descarta una ficha de su misma IP pública. Por qué: si no, un servidor que se alcanzó una vez (o solo desde su casa) entra a la libreta y la llena de nodos muertos, o un nodo detrás del mismo módem descarta por error a su vecino.
Prueba: pendiente «NodoSoloConAlcanceSostenido», «NodoNoDescartaFichaDeSuMismaIpPublica».

## Las conexiones de nodo no le quitan lugar a los usuarios
Carpetas: src/server/servidor_red*, src/server/proteccion*, src/server/*nodo*
Las conexiones de nodo tienen su propio cupo y nunca usan el lugar de los usuarios. Un saludo de nodo bien hecho no cuenta como falla de entrada en la protección. Por qué: si no, el tráfico de la lista deja afuera a la gente del servidor, o un servidor bloquea a los nodos que le hablan bien.
Prueba: tests/prueba_servidor_nodo.cpp («ServidorNodoNodoLlenoNoFrenaEntradaDeUsuarios», «ServidorNodoSaludoDeNodoNoCuentaComoFalla»).

## Una sola puerta es una sola fuente
Carpetas: src/client/*libreta*, src/client/*explorar*, src/client/ui/explorar*, src/common/protocol/libreta*
Los nodos que dio una misma puerta (un servidor donde entraste, un directorio, un enlace de entrada) cuentan como una sola fuente. Con una sola fuente, Explorar dice «lista parcial». Los nodos a un servidor se le piden solo con la sesión ya entrada. Por qué: si no, una sola puerta mentirosa da nodos falsos que esconden salas y el programa cree que son varias redes.
Prueba: pendiente «PuertaUnicaConNodosFalsosSeMarcaParcial».

## El enlace de entrada no conecta solo
Carpetas: src/client/*enlace_de_entrada*, src/common/protocol/*enlace_de_entrada*, src/client/ui/explorar*, src/client/ui/programa*
Pegar o abrir un enlace de entrada (`ventrik://red/...`) no conecta hasta tocar el botón. No acepta una IP privada, de esta PC, CGNAT o de enlace local. Muestra la huella y no la IP. Nunca hace que el servidor publique ahí. Por qué: si no, un enlace en un foro hace que el programa recorra la red de la casa o que un servidor publique su ficha donde el dueño no eligió.
Prueba: pendiente «EnlaceDeEntradaConIpPrivadaNoPasa», «EnlaceDeEntradaNoConectaSolo».

## La versión clásica nunca es nodo
Carpetas: src/server/*nodo*, src/server/servidor_red*, CMakeLists.txt
La compilación clásica (XP) solo pregunta y publica: no atiende el saludo de nodo ni guarda ni pasa la lista. Por qué: la HP de un núcleo no carga con la lista de otros (decisión del dueño, 2026-12-14).
Prueba: tests/prueba_soy_nodo.cpp («SoyNodoClasicaNoEsNodo»).

## El buzón repartido no muestra nada ni se llena
Carpetas: src/client/*report*, src/client/ui/report*, src/server/*buzon*, src/server/*nodo*, src/common/protocol/*buzon*, src/common/protocol/*report*, src/directory/**
El reporte se cierra con la llave pública del creador (fija en el programa) antes de salir de la PC; el texto nunca lleva direcciones IP ni la huella del equipo. Cada nodo tiene tope de lugar para reportes (cantidad y tamaño) y los borra a los 30 días. Para dejar un reporte vale la misma protección contra basura que la lista (prueba de trabajo, topes por IP y por red). Por qué: los nodos no son de confianza y no tienen que poder leer los reportes; sin topes, cualquiera llena el disco de un nodo (decisión del dueño, 2026-12-14).
Prueba: pendiente «ReporteVaCifradoSinIps», «BuzonRepartidoConTope», «ReporteVenceALos30Dias».

## La ficha firmada se comprueba sola
Carpetas: src/common/protocol/ficha_firmada*, src/server/*nodo*, src/common/protocol/*cajon*, src/client/*explorar*, src/client/*libreta*
Una ficha que no viene de un directorio de confianza se acepta solo si `es_ficha_firmada_valida` da verdadero: la huella sale de la clave que trae, la firma cubre la clave, la fecha y la ficha entera, la fecha no está a más de 2 h en el futuro ni pasó de 30 min de vida más 2 h de margen, y la ficha pasa `es_ficha_publica_aceptable` con `ReglasDeEnlace{}` (sin IP de la casa, sin puerto bajo, por relay sin IP). Por qué: sin directorio que la mire, cualquiera podría poner en la lista un servidor ajeno, cambiarle el nombre o la dirección, o repartir una ficha vieja para siempre.
Prueba: tests/prueba_ficha_firmada.cpp («FichaFirmadaCambiadaNoPasa», «FichaFirmadaConOtraClaveNoPasa», «FichaFirmadaVencidaNoPasa», «FichaFirmadaDelFuturoNoPasa», «FichaFirmadaPorRelayConIpNoPasa», «FichaFirmadaConIpPrivadaNoPasa»).

## Una sola red no llena la libreta
Carpetas: src/common/protocol/libreta*, src/client/*libreta*, src/server/*nodo*
En la libreta de nodos entran como mucho 2 nodos de una misma red (/24 en IPv4, /48 en IPv6) por cubeta y 8 en total, contando los activos y los que esperan; también al leerla de programa.dat. Por qué: si no, quien tiene muchas IPs de un mismo proveedor llena la libreta de otro con nodos suyos y le esconde el resto de la red.
Prueba: tests/prueba_libreta_nodos.cpp («LibretaNodosUnaRedNoLaLlena», «LibretaNodosUnaRedNoLlenaUnaCubeta»).

## Un nodo viejo que contesta no se cambia por uno nuevo
Carpetas: src/common/protocol/libreta*, src/client/*libreta*, src/server/*nodo*
Con la cubeta llena, un nodo nuevo queda en espera y no saca a nadie. Un activo sale solo con 3 fallos seguidos y un reemplazo en espera de su misma cubeta; contestar le borra los fallos. Sin reemplazo, el que falla se queda. Por qué: si no, quien crea muchas huellas nuevas reemplaza a los nodos buenos; y si la PC se queda sin internet, todos fallan y la libreta se vaciaría.
Prueba: tests/prueba_libreta_nodos_fallos.cpp («LibretaFallosViejoQueContestaNoSePierde», «LibretaFallosTresFallosDejanLugarAlDeEspera», «LibretaFallosSinReemplazoNoSacaAlQueFalla»).

## La libreta guarda solo nodos públicos que contestaron directo
Carpetas: src/common/protocol/libreta*, src/client/*libreta*, src/server/*nodo*
`anotar_nodo` se llama solo con la dirección a la que uno se conectó y el nodo contestó directo: nunca la que un nodo dice de otro sin probarla, nunca la de un relay. Rechaza la propia huella, 127.x (también en las pruebas: no hay interruptor para permitirlo), privadas, CGNAT, enlace local, zona IPv6 y puerto menor a 1024 (`es_direccion_aceptable` con `ReglasDeEnlace{}`). Leer la libreta de programa.dat pasa cada nodo por `anotar_nodo` y tiene tope de cantidad. Por qué: si no, un nodo mentiroso hace que los demás le peguen a un tercero o al relay, o un archivo cambiado mete la red de la casa en la libreta.
Prueba: tests/prueba_libreta_nodos.cpp («LibretaNodosNoAceptaPrivadaNiPuertoBajo», «LibretaNodosNoSeGuardaASiMisma») y tests/prueba_libreta_nodos_bytes.cpp («LibretaBytesDescartaNodoPrivado», «LibretaBytesCantidadExageradaNoPasa»); pendiente «NodoSeAnotaConLaDireccionQueContesto» (paso 3).

## El intercambio de nodo solo acepta lo pedido y no se queda quieto
Carpetas: src/common/protocol/*nodo*, src/server/*nodo*
Un 130 con una ficha que nadie pidió, un 128 de un cajón fuera de la máscara o repetido, o un 129 de algo que no se mandó cortan el intercambio. Los dos lados cortan si el reloj del otro (126 o 127) está a más de 7.200 s. Un intercambio sin ningún marco en 10 s se corta, y a los 60 s siempre. Todo lo que manda el nodo, atendido o saliente, cuenta para la subida total por minuto; sin lugar, se corta. Los topes y plazos usan `Instante`, nunca la fecha de la PC. Por qué: si no, un nodo ajeno mete fichas que nadie pidió, unas pocas IPs ocupan los 4 lugares con intercambios quietos, una máscara mentirosa tapa la subida de la casa, o cambiar la hora reabre los topes.
Prueba: tests/prueba_intercambio_nodo.cpp («IntercambioNodoFichaNoPedidaCorta», «IntercambioNodoRelojMuyDistintoEnLaRespuestaCorta», «IntercambioNodoQuietoDiezSegundosCorta»), tests/prueba_servidor_nodo.cpp («ServidorNodoMascaraMentirosaChocaConLaSubidaTotal»), tests/prueba_nodo_salida.cpp («NodoSalidaTopesDeNodoNoMiranLaFecha»).

## Las fichas sin comprobar no llenan la lista del nodo
Carpetas: src/common/protocol/*nodo*, src/server/*nodo*
Una ficha con `fallo` no cuenta para el tope de 2.000 ni para los topes por IP, red o relay; se recuerdan como mucho 256. Las sin comprobar entran como mucho 256 por red (/24, /48) del nodo que las pasó, además de los topes por la dirección de la ficha. El tope por relay (32) se cuenta por huella y camino del relay (IP por /64, o el nombre), sin el puerto. Por qué: si no, un solo nodo llena la lista con fichas de claves nuevas que nunca pasan, o con «relays» de huella inventada, y las fichas buenas no entran hasta que aquellas vencen (2,5 h).
Prueba: tests/prueba_lista_de_nodo.cpp («ListaDeNodoFichaQueFallaNoOcupaLugar», «ListaDeNodoPendientesDeUnNodoConTopePropio», «ListaDeNodoRelaysInventadosConElMismoCaminoChocanConElTope»).

## Las comprobaciones por cajón tienen tope total y por red
Carpetas: src/common/protocol/*nodo*, src/server/*nodo*, src/server/*comprob*
Además de una comprobación por IP de destino cada 30 min (decisión del dueño, 2026-12-14), un nodo comprueba como mucho 8 direcciones de una misma red de destino (/24, /48) cada 30 min y 20 por minuto en total, siempre a puerto 1024 o mayor. Por qué: con claves gratis, un nodo mentiroso reparte fichas que apuntan a toda una red o a miles de víctimas, y cada nodo de la red las recorre.
Prueba: tests/prueba_lista_de_nodo_comprobar.cpp («ComprobarListaDeNodoComprobacionPorCajonUnaVezCada30MinPorIp», «ComprobarListaDeNodoComprobacionesConTopeTotalYPorRed»).

## Una renovación con la misma dirección sigue comprobada
Carpetas: src/common/protocol/*nodo*, src/server/*nodo*
Una ficha renovada con la misma dirección firmada sigue `comprobada` hasta 30 min después de su última comprobación; con otra dirección vuelve a sin comprobar. Por qué: si no, cada renovación pide otra comprobación, el tope por IP la frena y el nodo deja de pasar fichas buenas hasta 30 min.
Prueba: tests/prueba_lista_de_nodo.cpp («ListaDeNodoRenovacionConLaMismaDireccionSigueComprobada»).

## Lo que se baja solo nunca se abre solo
Carpetas: src/client/descargas*, src/client/motor_de_archivos*, src/client/bajados*, src/client/ui/programa*, src/client/ui/servidor*, src/common/tipos_de_archivo*
Un archivo se baja sin clic solo si es de la lista cerrada de `se_puede_bajar_solo` (fotos, música, video y texto), pasa `es_nombre_de_archivo_valido` y no es `es_tipo_prohibido`, entra en el tope elegido y en 200 MB por día, y lleva la marca de internet. Antes de tomar su nombre en Descargas lo analiza el ClamAV del propio programa, en el hilo aparte del hilo de archivos con prioridad baja: si no se puede analizar (sin ClamAV, firmas o base mal, poca memoria, XP sin ClamAV, cualquier error) no se baja solo y queda el botón «Descargar»; si encuentra algo, se borra y se avisa (decisión del dueño, 2026-12-14). Nunca se abre, se muestra en miniatura ni se reproduce sin un clic. En la clásica viene apagado. Por qué: la marca `analizado` la pone el servidor y un servidor trucho puede mentir; lo único que frena un archivo armado es que nadie lo abra sin querer (servidor trucho, falla 1, 2026-12-14). Cambiar qué se baja solo es decisión del dueño.
Prueba: tests/prueba_descargas.cpp («Solo se baja solo lo chico, analizado, de un tipo inofensivo y hasta 200 MB por día»), tests/prueba_trucho_bajada_sola.cpp («LoBajadoSoloNoSeAbreSolo», «BajadaSolaConVirusSeBorra», «BajadaSolaSinAntivirusNoSeBaja», «BajadaSolaQueNoSePudoAnalizarNoSeBaja», «BajadaSolaSinAnalizarVuelveAlBoton»).

## Las piezas de Windows se cargan con la ruta entera
Carpetas: src/client/**, src/server/**, src/common/**, src/relay/**, src/directory/**
Ninguna DLL se carga por nombre suelto (`LoadLibraryW(L"x.dll")`): se usa `cargar_de_sistema` (src/common/sistema.h) o `cargar_desde_carpeta_de_sistema`. Por qué: en XP no existe `SetDefaultDllDirectories` y Windows busca primero en la carpeta del programa; un archivo con nombre de pieza de Windows puesto ahí correría dentro de Ventrik (servidor trucho, falla 2, 2026-12-14).
Prueba: pendiente «SinCargaDeDllPorNombreSuelto».

## Antes de confirmar la huella no sale nada de la persona
Carpetas: src/client/conexion*, src/client/codigo_por_relay*, src/client/lista_del_directorio*, src/client/ping_por_relay*, src/client/envio_de_reportes*, src/common/cifrado/tls*
Con la huella sin confirmar, el programa manda solo el saludo y lee solo la respuesta al saludo y la cadena de claves, con su tope (`kMaximoCuerpoCadena`). El nombre, la clave, la firma, la contraseña, el código de equipo y la invitación salen recién con la huella confirmada o con la cadena firmada por la huella vieja. Por qué: todo lo que se lee o se manda antes de la huella lo ve cualquiera que se ponga en el medio (Wi-Fi pública, DNS, relay) (servidor trucho, 2026-12-14).
Prueba: tests/prueba_conexion.cpp («Con otra huella y sin cadena de claves, el programa solo saluda y corta con el aviso de huella»), tests/prueba_conexion_invitacion.cpp («Invitación al conectar: con la huella distinta, el servidor falso nunca recibe la invitación»).

## Lo que se saca de un comprimido nunca llega a la persona
Carpetas: src/client/comprimidos*, src/client/lista_de_7zip*, src/common/antivirus/**
Lo extraído de un comprimido se usa solo para analizarlo, dentro de la caja y en su carpeta temporal, y se borra al terminar; la persona recibe el archivo original, trabado mientras se analiza. `es_ruta_valida` pasa cada parte de la ruta por `es_nombre_de_archivo_valido` (letras invisibles y todos los nombres reservados de Windows), sin lista propia. Por qué: mientras lo extraído no salga de la caja, un nombre raro adentro no hace daño (servidor trucho, falla 8, 2026-12-14).
Prueba: tests/prueba_trucho_7zip.cpp («RutaDe7zipConNombreReservadoNoPasa», «RutaDe7zipConLetrasInvisiblesNoPasa»); pendiente «LoExtraidoSeBorraYSeEntregaElOriginal».

## Las bajadas juntas no dejan el disco sin lugar
Carpetas: src/client/motor_de_archivos*, src/client/descargas*
Hasta 64 bajadas a la vez. Antes de empezar una, se suma lo que falta de todas las bajadas en curso, y tiene que quedar `kLibreMinimo` (1 GB) libre por encima de eso; ninguna sigue si en el disco de destino quedan menos de 1 GB. Por qué: un servidor trucho puede ofrecer varios archivos de casi 2 GB; sin el piso, llenan el disco de la persona (servidor trucho, falla 9, 2026-12-14).
Prueba: tests/prueba_trucho_espacio.cpp («BajadasJuntasRespetanElPisoDeLibre», «BajadaQueTerminoNoCuentaParaElPiso»).
