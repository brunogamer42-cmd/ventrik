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
