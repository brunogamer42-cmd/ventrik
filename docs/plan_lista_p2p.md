# Lista pública de PC a PC (borrador del plan, para aprobar)

Decisión del dueño (2026-12-14): sin servidores centrales. La lista pública de Explorar deja de depender de un directorio en la PC del dueño. Contra salas falsas alcanzan las huellas, las firmas y la seguridad que ya existe; quien hostea público acepta mostrar su IP, y el programa solo la oculta en lo que muestra.

## 1. Qué cambia, en dos frases
La lista de salas públicas ya no vive en la PC del dueño: cada servidor público guarda una copia y la pasa a otros servidores, y los programas la piden a varios. Si la PC del dueño está apagada, la lista anda igual; lo único nuevo es que alguien recién instalado necesita una primera puerta de entrada.

## 2. Primer contacto (cómo se entra a la red sin servidor)
En este orden, quedándose con los que contestan:
1. **PCs ya conocidas:** libreta de nodos que contestaron antes (en programa.dat).
2. **Servidores donde entraste:** al conectarte por invitación (enlace, código corto o IP), el programa le pide unos pocos nodos por la misma conexión cifrada. Cualquier invitación sirve de puerta.
3. **Guardados:** los servidores de la estrella.
4. **Red local:** la búsqueda que ya existe.
5. **Directorios agregados a mano** y **enlaces de entrada** (`ventrik://red/...`) que cualquiera pega en un foro o chat.

Alguien recién instalado, sin invitación, sin red local y sin enlace de entrada ve Explorar vacío con «Para ver la lista pública, entrá una vez a cualquier servidor o pegá un enlace de entrada». Después recuerda los nodos.

## 3. Publicar y buscar
- **Nodos:** servidores con «Aparecer en la lista pública» que se alcanzan directo, y quien corra ventrik_directorio.exe. Cada nodo guarda la lista entera (tope de 2.000 fichas, como hoy). Programas, servidores con el relay en uso y la versión clásica (XP) nunca son nodos: solo preguntan y publican. Relay marcado sin relays en la lista = apagado (puede ser nodo).
- **Encontrar nodos:** libreta estilo Kademlia; los contactos viejos que contestan no se cambian por nuevos.
- **Publicar:** ficha firmada con la clave del servidor, con fecha y prueba de trabajo, a unos pocos nodos; se renueva como hoy y vence sola si deja de renovarse. Con el relay en uso, la ficha la entrega el relay: el servidor nunca se conecta directo a un nodo para publicar, así los nodos no ven su IP.
- **Explorar:** contacta como mucho 3 nodos, solo con Explorar abierto, primero directorios agregados y Guardados. Nunca contacta un servidor por estar en la lista (el ping sigue yendo solo al elegido).
- **Pasarse la lista:** dos nodos comparan una huella por cajón y se mandan solo lo que cambió.
- **Buscar:** el programa baja la lista de 2 o 3 nodos de redes distintas, las junta y busca en la PC; sin respuesta, la copia guardada con su fecha.
- **Protección (lo que ya existe):** firma con la huella, prueba de trabajo, topes por IP/red/relay, comprobación de alcance, plegado de nombres, ficha por relay sin IP, juntar varios nodos, Guardados como contactos fijos.
- **Que no se trabe (lo importante):** topes por IP o red de pedidos, conexiones a medio saludar y subida (los del directorio); nada se contesta más grande que la pregunta; TCP con TLS; todo en la vuelta de red que ya existe; la voz nunca depende de la lista.

## 4. IP (corto)
- Quien abre un servidor público acepta mostrar su IP, igual que al compartir su enlace. No se esconde a nivel de red (nada de rebotes ni tipo Tor).
- El programa no la muestra en pantallas ni en la lista visible si no hace falta.
- Sigue: una ficha por relay nunca lleva IP; con el relay prendido no se abre UPnP.
- Con el relay en uso, ni la ficha ni la conexión muestran la IP a los nodos: publica el relay y el servidor no es nodo.
- Quien mira la lista muestra su IP solo a los 3 nodos (como mucho) que contacta Explorar, y al servidor que elige.
- Reportes: el texto nunca lleva IPs ni la huella del equipo; los nodos que lo guardan no lo pueden leer.

## 5. Etapa 7: qué se aprovecha
- **Se aprovecha:** fichas 112/113 (con firma propia), prueba de trabajo, topes, plegado, comprobación de alcance, reglas de ficha aceptable, Explorar entero, Reportar (cambia adónde va: buzón repartido).
- **Queda opcional:** ventrik_directorio.exe como nodo fijo y puerta de entrada que cualquiera corre; Ajustes > Directorios.
- **Se tira:** el Oficial (`kEnlaceDirectorioOficial`), el paso 7.6, el DNS dinámico, la casilla «Oficial» y los reportes por GitHub (nunca se hicieron; los reemplaza el buzón repartido). En «Mis reportes» ya no hay estado: solo «enviado».

## 6. Otras partes que dependen de una PC del dueño (docs/diseno.md)
- 1077, 1078, 1080, 1603: directorio oficial (lo resuelve este plan).
- 1578: buzón de reportes en la PC del creador.
- 1029, 1604-1609, 1677: relay oficial sin dueño; si fuera la PC del dueño, mismo problema.
- 1090, 1146: los códigos cortos solo los resuelve el relay (el enlace completo anda sin él).
- 1061: «Probar desde internet» necesita directorio o relay.
- 1161: Amigos entra por el directorio y el relay de Ventrik.
- Las actualizaciones (899) salen de GitHub.

## 7. Pasos, riesgos, consumo
**Pasos (cada uno con su prueba):**
1. Ficha que se sostiene sola (firmada, comprobable). Prueba: cambiada, vencida o por relay con IP no pasa.
2. Libreta de nodos estilo Kademlia. Prueba: una sola red no la llena; un contacto viejo que contesta no se pierde.
3. El servidor como nodo (guarda y pasa la lista por cajones). Prueba: 3 nodos en 127.0.0.1 quedan iguales; fichas en masa desde una IP chocan con el tope.
4. El servidor publica, directo y por relay. Prueba: por relay sin IP; con relay prendido no abre UPnP.
5. Primer contacto. Prueba: un programa nuevo con una sola invitación ve la lista.
6. Explorar lee de la red y se saca el Oficial. Prueba: un nodo que esconde salas no lo logra.
7. ventrik_directorio.exe como nodo fijo opcional.
8. Estrés y ataques (como el 7.7), también en la clásica, con canarios.
9. Cierre: docs, invariantes, medición en la HP con XP.

**Riesgos:** pocos nodos al principio; muchos hosts con CGNAT o XP van por relay y no son nodos; relojes mal puestos (márgenes); nombres parecidos sin árbitro; más código que habla con internet (fuzzing).

**Consumo en XP (se mide en el paso 9, sin números todavía):** sin hilos nuevos, prueba de trabajo con prioridad mínima, refrescos espaciados, RAM acotada por el tope de 2.000 fichas; el programa solo trabaja con Explorar abierto; servidores XP por relay no son nodos.

## 8. Preguntas al dueño (con recomendación)
1. ¿Lista copiada entera o repartida por partes? Copiada entera; Kademlia solo para encontrar nodos.
2. ¿Quién es nodo? Servidores públicos que se alcanzan directo, más directorios voluntarios. **Decidido (2026-12-14):** nunca un servidor con el relay en uso ni la versión clásica; con relay en uso publica el relay.
3. ¿Puerto? El mismo del servidor, con un saludo propio (no hay que abrir otro).
4. ¿Recién instalado sin invitación? Mensaje honesto y enlace de entrada. Opcional: archivo firmado en GitHub con puertas de voluntarios.
5. ¿Reportes? **Decidido (2026-12-14): buzón repartido**, en todas las versiones, en lugar de GitHub. El reporte se cierra con la llave pública del creador (fija en el programa) y se guarda en 3 nodos durante 30 días; los nodos no lo pueden leer y la PC del creador los junta cuando se prende. Misma protección contra basura que la lista (prueba de trabajo, topes por IP y red) y tope de lugar por nodo (cantidad y tamaño). Sin IPs ni huella del equipo en el texto. Anda en XP, sin navegador ni cuenta. Si esos 3 nodos se apagan antes de que el creador lo junte, ese reporte se pierde (se dice así en la ayuda). Un directorio agregado a mano puede seguir teniendo buzón. «Mis reportes» muestra que se envió, sin respuesta.
6. ¿Relay oficial en la PC del dueño? No; solo relays propios o de la comunidad.
7. ¿Nombres parecidos? Mostrar los dos con aviso «nombre parecido», salvo el que está en Guardados.
8. ¿El Oficial ya publicado? Sacarlo y guardar la clave.
9. ¿Mirar la lista muestra la IP? **Decidido (2026-12-14):** Explorar contacta como mucho 3 nodos, solo abierto, primero directorios agregados y Guardados; nunca un servidor por estar en la lista. Reemplaza la regla vieja «la lista sola no le manda nada a nadie».

## 9. Cambios a docs/diseno.md (para aprobar)
- 1071: el servidor publica su ficha firmada en la red de servidores públicos.
- 1077: «Sin directorio central»: quién es nodo y el primer contacto.
- 1078: sin red se ve la copia guardada; los códigos cortos siguen en el relay.
- 1079: los directorios quedan como nodos opcionales agregados a mano.
- 1080: la huella va firmada en la ficha; «vale la del conocido» se queda.
- Sección nueva «Red repartida de la lista pública»: puntos 2 a 4, más quién nunca es nodo (relay en uso, clásica), la ficha por el relay y el tope de 3 nodos de Explorar.
- 737: la regla de las comprobaciones vale también para los nodos.
- 1061: «un nodo, un directorio agregado o el relay».
- 1161: Amigos usa esta red; la puerta pasa a ser «servidores donde entraste».
- «Reportes de errores y sugerencias»: buzón repartido en lugar de GitHub (o a un directorio agregado a mano); «Mis reportes» solo dice «enviado»; fila «Reportes» en «Costos fijos».
- 1603: «lo llevan los servidores públicos».
- 1029, 1604, 1677: sin relay oficial en la PC del dueño.
- 1652: texto de la etapa 7.
- Aparte: invariantes («Solo los directorios elegidos» pasa a publicar en la red, por relay si está en uso; «Mirar la lista…» con el tope de 3 nodos; «Las pruebas nunca contactan al directorio oficial» pasa a «Las pruebas solo contactan 127.x»; más 12 reglas nuevas del filtro de diseño) y docs/plan_etapa7.md 7.6.

## Paso 2: libreta de nodos
**Diseño (solo datos en memoria, sin red, hilos, archivos ni reloj):** `src/common/protocol/libreta_nodos.h` (`LibretaDeNodos`, `Nodo`, `anotar_nodo`, `anotar_fallo`, `nodos_mas_cercanos`, `escribir_libreta`, `leer_libreta`).
- **Id = huella** (32 bytes). Cubeta = bits iguales al principio entre la huella propia y la del nodo (distancia XOR, 256 cubetas).
- **k = 8** activos por cubeta, **2 en espera** por cubeta; topes totales 256 activos y 64 en espera (RAM ~25 KB, también en XP).
- **Por red** (/24 IPv4, /48 IPv6, activos y espera juntos): 2 por cubeta y 8 en total. Una sola red no la llena.
- **Regla de Kademlia:** cubeta llena → el nuevo espera, nunca saca a nadie. Contestar pone `visto = ahora`, borra fallos y lo pasa al final. **3 fallos seguidos** y un reemplazo en espera de su cubeta → sale y entra el más nuevo de la espera. Sin reemplazo se queda (si la PC se queda sin internet, la libreta no se vacía). Un nodo en espera que falla sale.
- **Solo entra quien contestó directo**, con esa dirección; rechaza la propia huella, 127.x (también en pruebas), privadas, CGNAT, enlace local, zona IPv6 y puerto < 1024 (`es_direccion_aceptable` con `ReglasDeEnlace{}`).
- **Más cercanos:** copia de los activos ordenada por XOR al id pedido, cortada a N.
- **Bytes** (para programa.dat, otro paso): dos listas `u16` cantidad + (32 bytes id, dirección, `u64` visto). Al leer, tope de cantidad (256 / 64, si no, error) y cada nodo pasa otra vez por `anotar_nodo`; uno que no pasa se descarta sin error; con error queda vacía. `fallos` no se guarda.
- **No hace:** refrescar cubetas, pedir nodos, saber quién es nodo (pasos 3 y 5).
- **Pedidos:** p2p-2-A1 (cabecera), A2 (`libreta_nodos.cpp`: cubeta, red y anotar), A2b (`libreta_nodos_fallos.cpp`: fallos y más cercanos; casos `LibretaFallos*`), A3 (`libreta_nodos_bytes.cpp`, aparte para que cada .cpp quede corto). Pruebas: tests/prueba_cab_libreta_nodos.cpp, tests/prueba_libreta_nodos.cpp, tests/prueba_libreta_nodos_fallos.cpp, tests/prueba_libreta_nodos_bytes.cpp (hay que sumarlos a CMakeLists.txt).

**Filtro de diseño:**

| Situación | Qué pasa con la libreta | Falla / regla |
|---|---|---|
| Relay prendido | El servidor no es nodo, pero usa la libreta para preguntar; nunca se guarda a sí mismo | Que entre la dirección del relay como nodo → «La libreta guarda solo nodos públicos que contestaron directo» |
| Relay apagado | El servidor es nodo y tiene libreta; se rechaza su propia huella | Cubierta por «Con el relay en uso el servidor nunca es nodo» |
| UPnP | El módem borra el mapeo en <15 s: el nodo deja de contestar | Sale al 3.er fallo si hay reemplazo; si no, se queda sin daño |
| Firewall | Quien no recibe conexiones nunca contesta directo, así que no entra | Ninguna nueva |
| NAT / CGNAT | IP privada o 100.64/10 se rechaza; dos nodos tras el mismo módem cuentan como la misma red | Ninguna nueva (vecino no se descarta: el tope es por red, no por IP) |
| Red local | Nodos de la casa no entran a la libreta (se usan aparte, nunca se pasan) | **Choque con la prueba del paso 3** (3 nodos en 127.0.0.1): esos nodos van como puertas fijas fuera de la libreta, no se afloja el filtro |
| XP | Solo pregunta; sin hilos, ~25 KB, búsquedas lineales sobre ≤ 320 | Ninguna nueva |
| Sin internet | Todos fallan | Sin reemplazo no sale nadie → «Un nodo viejo que contesta no se cambia por uno nuevo» |
| Muchas IPs de un proveedor | Llenaría cubetas | «Una sola red no llena la libreta» |
| programa.dat cambiado | Nodos privados o cantidades enormes | Tope de cantidad y `anotar_nodo` al leer |

## Paso 3: el servidor como nodo
**Diseño:** el corazón son funciones puras en `src/common/protocol` (mensajes, lista con cajones, intercambio como máquina de estados sin sockets); el servidor solo las conecta a la vuelta de red que ya existe. Sin hilos nuevos, sin base, sin reloj propio (`ahora` entra como parámetro).

**Soy nodo (un solo lugar):** `puede_ser_nodo(bool clasica, const ConfigDeRed&, const ConfigDeLista&)` en `lista_del_servidor.h`, junto a `relay_en_uso`: `!clasica && lista.aparecer && !relay_en_uso(red)`. Relay marcado sin relays = apagado (lo da `relay_en_uso`). `Opciones::clasica` vale `true` cuando se compila con `VENTRIK_CLASICA` (las pruebas lo pueden poner a mano en la moderna). Si no es nodo (también en la clásica), un 126 bien hecho no se atiende: se contesta `directorio_negado` (122, `no_permitido`, 8 B) y se cierra, sin contar falla (invariante «Las conexiones de nodo no le quitan lugar a los usuarios»); uno mal hecho cuenta como falla, como hoy. Desde que llega un 126 la conexión sale del cupo de usuarios y entra al cupo de nodos. Con el cupo de nodos lleno o pasado un tope por IP, un 126 bien hecho también recibe 122 y se cierra sin contar falla (filtro). La salida corre solo si `puede_ser_nodo` (filtro). Al dejar de ser nodo (se prende el relay, se saca «Aparecer»): corta los intercambios en curso y vacía la lista.

**Mensajes** (dentro de TLS, mismo puerto; el 126 reemplaza al `hola` en el estado `saludando` y pasa la conexión a `Estado::nodo`; cuerpo máximo de una conexión de nodo 40.960 B):
| Nº | Nombre | Campos | Topes |
|---|---|---|---|
| 126 | `nodo_hola` | `u16` protocolo mín., `u16` máx., `u64` ahora (s), `u16` fichas, 64 × `u64` resumen de cajón | 526 B fijos; reloj a más de 7.200 s → se corta |
| 127 | `nodo_cajones` | `u16` protocolo, `u64` ahora, `u16` fichas, `u64` máscara de cajones distintos | 20 B (más chico que el 126); máscara 0 → listo, se cierra; reloj a más de 7.200 s → quien llamó corta (filtro) |
| 128 | `nodo_indice` | `u8` cajón, `u16` n, n × (32 B huella, `u64` fecha), ordenado por huella sin repetir | cajón < 64, n ≤ 128, solo cajones de la máscara, uno por cajón |
| 129 | `nodo_pedir_fichas` | `u8` n, n × 32 B huella | 1 ≤ n ≤ 8; solo huellas del 128 que yo mandé; uno en vuelo por lado |
| 130 | `nodo_fichas` | `u8` n, n × ficha firmada (`escribir_ficha_firmada`) | n ≤ 8, solo de las pedidas; nunca se manda una ficha que nadie pidió |
| 131 | `nodo_listo` | vacío | cada lado lo manda cuando ya no pide nada; con los dos listos y nada pendiente, quien llamó cierra |

**Cajones:** 64. Cajón = `huella[0] >> 2`. Resumen del cajón = primeros 8 bytes (LE) de `resumir()` sobre (huella 32 B + fecha `u64`) de cada ficha del cajón, en orden de huella; cajón vacío = 0. Antes de resumir se vencen las fichas. **Ida y vuelta:** A manda 126 → B compara y manda 127 → A manda el 128 de cada cajón distinto → B contesta con su 128 de ese cajón recién al recibir el de A → cada lado pide (129) lo que le falta o tiene más viejo y recibe 130 → 131. Los dos lados se piden: un nodo vacío baja todo y nunca le borra nada al otro. **Topes por intercambio:** 60 s, 1 MiB recibido y 1 MiB mandado; pasado, se corta. Sin recibir ningún marco en 10 s también se corta (filtro). Los topes y plazos usan `Instante`; el `ahora` en segundos sirve solo para las fechas de las fichas (filtro).

**Dónde y cuánto guarda:** en memoria (`ListaDeNodo`: `std::map` por huella de `FichaFirmada`, más los 64 resúmenes con marca de «cambió»), sin base: las fichas viven 30 min y al reiniciar se bajan de otro nodo. RAM ≤ 2.000 × ~4,5 KB. **Vence** por fecha cada vuelta de lista (sin volver a verificar la firma): `ahora − fecha > 1.800 + 7.200`. **Admitir una ficha** (`admitir_ficha`, en este orden, lo barato primero): cajón y huella; si ya está con fecha igual o más nueva → igual/vieja; tope 2.000 (una renovación no cuenta); 128 por cajón; por IP de la ficha 4, por red (`red_del_nodo`, /24 y /48) 8, por relay 32, contado por huella y camino del relay (IP por /64, o el nombre), sin el puerto, como en el directorio (filtro); recién ahí `es_ficha_firmada_valida`. Una renovación reemplaza a la vieja sin contar dos veces. El intercambio nunca borra: solo el vencimiento. **Comprobada** (invariante «Por cajón solo viaja una ficha comprobada»): cada ficha guarda `sin_comprobar`, `comprobada` o `fallo`; entra sin comprobar (cuenta para los topes), y los resúmenes, los 128 y los 130 usan solo las comprobadas. La comprobación de alcance la pide la lista a un `Comprobador` (función que se le pasa); la de verdad es del paso 4 (la misma que al publicar). Una con `fallo` no se pasa ni se vuelve a comprobar hasta su renovación. (filtro) Una con `fallo` no cuenta para los 2.000 ni para los topes por IP, red o relay; se recuerdan como mucho 256 (sale la más vieja). Las sin comprobar entran como mucho 256 por red (/24, /48) del nodo que las pasó, además de los topes por la dirección de la ficha. Una renovación con la misma dirección firmada sigue comprobada hasta 30 min después de su última comprobación; con otra dirección vuelve a sin comprobar. La lista le pide al `Comprobador` como mucho una vez por IP de destino cada 30 min (decisión 1), 8 por red de destino cada 30 min y 20 por minuto en total (filtro). En las pruebas el comprobador aprueba sin red. **Topes del nodo** (en `Opciones`, para que las pruebas en 127.0.0.1 los ajusten): intercambios atendidos 2 cada 10 min por IP (IPv6 /64) con `TopePorIp`, 20 por minuto en total; 4 a la vez en total y 1 por IP; subida total 2 MiB por minuto (`Cubeta` en bytes; cuenta todo lo que manda el nodo, también la salida, y sin lugar el intercambio se corta (filtro)); las conexiones a medio saludar ya tienen `pendientes_por_ip` y `tiempo_para_saludar`. Cada 130 verifica como mucho 8 firmas, y el lado siguiente pide recién al procesarlo: el trabajo por vuelta queda acotado y la voz no espera.

**Salida:** cada `nodo_cada` (300 s; en pruebas, ms) y si no hay otro saliente, un intercambio con el siguiente de la rueda: primero las **puertas fijas** (`Opciones::puertas_de_nodo`, `std::vector<RelayConocido>`: camino y huella, fuera de la libreta, sin pasar por su filtro; en este paso solo con IP: una con nombre se salta, para no resolver DNS dentro de la vuelta (filtro)), después los activos de la libreta. Nunca consigo mismo (misma huella). TLS con la huella esperada (`relay::ConexionDeConsulta`). Si contesta, `anotar_nodo` (127.x lo rechaza la libreta, como se decidió); si falla, `anotar_fallo`. Un nodo nunca contacta las direcciones que traen las fichas. La libreta vive en memoria del servidor; guardarla y llenarla es del paso 5.

**Pedidos (en orden; cada uno un archivo ≤ 150 líneas):**
- p2p-3-0 (carril Claude, masticado): `TipoMensaje` 126 a 131 en `mensajes.h`; `puede_ser_nodo` en `lista_del_servidor.h`; `Opciones` (`clasica`, `puertas_de_nodo`, `nodo_cada`, topes del nodo), `Estado::nodo` y el puntero al intercambio en `Conexion` (`servidor.h`); CMakeLists.
- p2p-3-A1 `src/common/protocol/nodo_mensajes.h` (structs, constantes `kCajonesDeNodo` 64, `kMaximoFichasPorCajon` 128, `kMaximoFichasPorPedido` 8, `kMaximoCuerpoNodo` 40.960, `kProtocoloDeNodo` 1) · A2 `nodo_mensajes.cpp` (`escribir`/`leer` de los seis, con cada longitud validada).
- p2p-3-B1 `src/common/protocol/lista_de_nodo.h` (`ListaDeNodo`, `TopesDeNodo`, `enum class Admision`, firmas) · B2 `lista_de_nodo.cpp` (`admitir_ficha`, `vencer_fichas`, conteos por IP/red/relay/cajón) · B3 `lista_de_nodo_cajones.cpp` (`cajon_de`, `resumenes`, `cajones_distintos`, `indice_de_cajon`, `que_me_falta`, `fichas_pedidas`).
- p2p-3-C1 `src/common/protocol/intercambio_nodo.h` (`IntercambioDeNodo`: `empezar_llamando`, `empezar_atendiendo(hola)`, `recibir(tipo, cuerpo, ahora)` → marcos a mandar, `terminado`, `cortado`, bytes) · C2 `intercambio_nodo.cpp` (127 a 131, orden y validación de lo pedido) · C3 `intercambio_nodo_lados.cpp` (arranque de cada lado, topes de tiempo y bytes).
- p2p-3-D1 `src/server/nodo_del_servidor.h` (`NodoDelServidor`: lista, libreta, topes, entrantes por id de conexión, un saliente, rueda de puertas; funciones puras `siguiente_de_la_rueda` y `al_terminar_salida` para probar sin red) · D2 `src/server/nodo_atender.cpp` (126 en `saludando` y marcos en `Estado::nodo`) · D3 `src/server/nodo_salida.cpp` (saliente: rueda, `ConexionDeConsulta`, libreta, sockets para la vuelta) · D4 (carril Claude, masticado): enganchar `atender`/`atender_hola` en `servidor.cpp`, los sockets en `servidor_red.cpp` y el apagado en `servidor_lista.cpp`.
- p2p-3-F1 `fuzz/fuzz_nodo.cpp`: los seis cuerpos y `IntercambioDeNodo::recibir` con marcos al azar.

**Pruebas** (sumar a CMakeLists.txt): `tests/prueba_cab_nodo_mensajes.cpp` (`CabNodoMensajes*`), `tests/prueba_nodo_mensajes.cpp` (`NodoMensajes*`: ida y vuelta, `IndiceDe129NoPasa`, `PedidoDeNueveNoPasa`, `CajonSesentaYCuatroNoPasa`, `IndiceDesordenadoNoPasa`), `tests/prueba_lista_de_nodo.cpp` (`ListaDeNodo*`: `FichasEnMasaDesdeUnaIpChocanConElTope`, `NueveDeUnaRedNoEntran`, `TreintaYTresPorUnRelayNoEntran`, `TopeDeDosMilFichas`, `CajonLlenoNoEntra`, `MilFichasDeUnaRedPorCajonChocanConElTope`, `FichaQueFallaNoSePasaPorCajon`, `SinComprobarNoSePasa`, `CajonConFichaPrivadaNoPasa`, `RenovadaReemplazaSinContarDos`, `ViejaNoReemplaza`, `VencidaSale`, `FirmaCambiadaNoEntra`, `FichaQueFallaNoOcupaLugar`, `PendientesDeUnNodoConTopePropio`, `RelaysInventadosConElMismoCaminoChocanConElTope`, `RenovacionConLaMismaDireccionSigueComprobada`, `ComprobacionPorCajonUnaVezCada30MinPorIp`, `ComprobacionesConTopeTotalYPorRed`), `tests/prueba_lista_de_nodo_cajones.cpp` (`CajonesDeNodo*`: `MismasFichasMismoResumen`, `DistintasDanMascara`, `QueMeFaltaPideSoloLoNuevo`, `SoloSeMandaLoPedido`), `tests/prueba_intercambio_nodo.cpp` (`IntercambioNodo*`: `TresListasQuedanIguales`, `SoloPasaLoQueCambio`, `VacioNoBorraAlOtro`, `RelojMuyDistintoCorta`, `PedidoDeLoQueNoMandeCorta`, `TopeDeBytesCorta`, `FichaNoPedidaCorta`, `RelojMuyDistintoEnLaRespuestaCorta`, `QuietoDiezSegundosCorta`), `tests/prueba_nodo_salida.cpp` (`NodoSalida*`, sin red: `NodoSeAnotaConLaDireccionQueContesto`, `FalloAnotaFallo`, `RuedaPrimeroPuertasFijas`, `NuncaConsigoMismo`, `TopesDeNodoNoMiranLaFecha`, `PuertaConNombreSeSalta`), `tests/prueba_soy_nodo.cpp` (`SoyNodo*`: `ClasicaNoEsNodo`, `ServidorPorRelayNoEsNodo`, `RelayMarcadoSinRelaysEsNodoComoApagado`, `SinAparecerNoEsNodo`), `tests/prueba_servidor_nodo.cpp` (`ServidorNodo*`, solo 127.0.0.1, fichas con IPs de documentación que nadie contacta: `TresNodosEn127QuedanIguales` (la prueba hace de cuarto nodo que siembra fichas y después compara la máscara de cada uno; en la clásica comprueba que ninguno atiende), `FichasEnMasaDesdeUnaIpChocanConElTope`, `TercerIntercambioDesdeUnaIpNoPasa`, `ClasicaNoEsNodo`, `ServidorPorRelayNoEsNodo`, `RelayMarcadoSinRelaysEsNodoComoApagado`, `AlPrenderElRelayDejaDeSerNodo`, `SaludoDeNodoNoCuentaComoFalla`, `NodoLlenoNoFrenaEntradaDeUsuarios`, `ConRelayNoConectaDirectoANodosDeLaLibreta`, `MascaraMentirosaChocaConLaSubidaTotal`).

**Queda para después:** publicar la ficha en los nodos, con prueba de trabajo, comprobación de alcance y por relay (paso 4); llenar la libreta pidiendo nodos, guardarla en programa.dat y el primer contacto (paso 5); que el programa baje la lista de los nodos y Explorar (paso 6); ventrik_directorio.exe como nodo (paso 7); buzón repartido.

**Decisiones (2026-12-14):**
1. Choque entre invariantes: el dueño eligió (c). Un nodo comprueba la dirección firmada de una ficha que llegó por cajón antes de pasarla: como mucho una comprobación por IP de destino cada 30 min por nodo, y solo a puerto ≥ 1024. En el paso 3 el `Comprobador` es una función; las pruebas usan uno que aprueba sin red y la comprobación de verdad entra en el paso 4 (hasta entonces un servidor real no pasa ninguna ficha).
2. Prueba de trabajo: el dueño eligió controlarla solo al publicar (en el primer nodo, paso 4). La ficha firmada del paso 1 no cambia.
3. «Nada se contesta más grande que la pregunta» vale para el saludo (127 < 126); la lista (128 y 130) va con topes de subida por intercambio, por IP y en total.
4. Las pruebas de 3 nodos vienen todas de 127.0.0.1: los topes se ajustan en `Opciones`, sin excepción por 127.x en el código.

**Filtro de diseño (paso 3):**

| Situación | Qué pasa con el nodo | Falla / regla |
|---|---|---|
| Relay prendido | No atiende el 126 (contesta 122) y vacía la lista | **La salida no estaba atada a `puede_ser_nodo`**: un intercambio saliente mostraría la IP a los nodos → (filtro) la salida corre solo si `puede_ser_nodo`; «Con el relay en uso la ficha va por el relay» («ConRelayNoConectaDirectoANodosDeLaLibreta», sumada a las pruebas) |
| Relay apagado | Es nodo: atiende y sale | «Con el relay en uso el servidor nunca es nodo» |
| Relay marcado sin relays | Cuenta como apagado (lo da `relay_en_uso`); al sumar un relay a la lista deja de ser nodo | Cubierta por «AlPrenderElRelayDejaDeSerNodo» |
| UPnP | El módem borra el mapeo en <15 s y no deja entrar desde la casa: casi nadie le entra, pero su salida anda y los dos lados se piden, así que igual se llena y reparte | Nadie lo anota (solo se anota quien contestó a una salida). Sus propias fichas y las de vecinos con su misma IP no se pueden comprobar desde adentro → «Un servidor es nodo solo con alcance sostenido» («NodoNoDescartaFichaDeSuMismaIpPublica», paso 4) |
| Firewall | Igual que UPnP: solo sale | Ninguna nueva |
| NAT / CGNAT | Puede ser nodo y solo sale; varios servidores tras una IP de CGNAT se reparten el tope por IP (1 a la vez, 2 cada 10 min) | Se degrada solo lo que atiende a otros, no su propia salida. Ninguna nueva |
| Red local | Las conexiones de la casa pasan por los mismos topes; las fichas con IP privada no entran | «Lo que entra por libreta, cajón o enlace de entrada tiene que ser público» |
| XP (clásica) | No es nodo, no sale, no guarda lista; contesta 122 al 126 | «La versión clásica nunca es nodo» |
| Sin internet | Cada salida falla y anota fallo; la libreta no se vacía; las fichas vencen a las 2,5 h | Una puerta fija con nombre necesitaría resolver DNS dentro de la vuelta → (filtro) en este paso las puertas van solo con IP |
| Fichas en masa desde una IP | Topes por la dirección de la ficha (4 / 8 / 2.000 / 128 por cajón) | «En los cajones los topes cuentan por la dirección de la ficha». **Falla 1:** las fichas que fallan ocupan el tope 2.000 hasta vencer, y las sin comprobar de un solo nodo pueden llenarlo → regla nueva «Las fichas sin comprobar no llenan la lista del nodo» (filtro). **Falla 2:** el tope por relay contaba solo la huella del relay, que se inventa gratis → mismo tope por camino del relay (filtro) |
| Intercambios a medio hacer | 4 a la vez, 1 por IP, 60 s | **Falla:** un intercambio quieto ocupa su lugar 60 s → se corta a los 10 s sin marcos (filtro); regla nueva «El intercambio de nodo solo acepta lo pedido y no se queda quieto» |
| Nodo que miente en sus resúmenes | Máscara con los 64 cajones: el otro manda todos sus 128 (≤ 330 KB) y le piden todo | Topes de 1 MiB por intercambio y 2 MiB/min en total; (filtro) la subida total cuenta también la salida y sin lugar se corta («MascaraMentirosaChocaConLaSubidaTotal») |
| Nodo que manda fichas no pedidas o viejas | 130 con fichas que nadie pidió; versión vieja de una ficha | No pedida → se corta (no había prueba: «FichaNoPedidaCorta»); vieja → `admitir_ficha` la rechaza («ViejaNoReemplaza»), vencida → «FichaFirmadaVencidaNoPasa» |
| Martillar a un tercero con la comprobación por cajón | Fichas con claves nuevas apuntando a muchas IPs de una víctima o a muchas víctimas | Una por IP cada 30 min (decisión 1) no frena barrer una /24 ni muchas víctimas → regla nueva «Las comprobaciones por cajón tienen tope total y por red» (filtro). Además, una renovación volvía a pedir comprobación y el tope por IP dejaba de pasar fichas buenas hasta 30 min → regla nueva «Una renovación con la misma dirección sigue comprobada» |
| Saturar conexiones para quitarle lugar a la voz | Desde el 126 la conexión va al cupo de nodos; antes, a medio saludar, por la protección de siempre | «Las conexiones de nodo no le quitan lugar a los usuarios»; (filtro) con el cupo de nodos lleno o pasado un tope por IP, un 126 bien hecho recibe 122 sin contar falla |
| Reloj mal puesto | 126 a más de 7.200 s se corta; el 127 no se miraba | (filtro) quien llamó también corta si el 127 trae un reloj a más de 7.200 s; los topes y plazos usan `Instante`, no la fecha, para que cambiar la hora no los reabra → «El intercambio de nodo solo acepta lo pedido y no se queda quieto» |
| Lista grande desde un solo nodo | 2.000 fichas no entran en un intercambio (1 MiB) ni en 60 s con 8 por pedido | No es falla: se completa en varias vueltas y nada se borra |
