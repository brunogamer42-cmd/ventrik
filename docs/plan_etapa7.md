# Etapa 7: lista pública (borrador del plan, para aprobar)

Lo que pide la etapa (docs/plan.md:113): el directorio (puerto 7702 y DNS dinámico) y agregar otros directorios; búsqueda por nombre, IP y región; copia guardada cuando el directorio está apagado; buzón de reportes y botón Reportar, sin captura todavía. Pantallas: Explorar servidores (docs/pantallas/Explorar.png) y Reportar (docs/pantallas/Reportar.png). Prueba a mano: apagar el directorio y entrar igual a un servidor guardado.

Lo que ya está y se reusa: el relay (src/relay/: cuentas por IP, filtros, prueba de trabajo, prueba de puerto desde internet, códigos cortos con huella lenta Argon2id, registro con rotación, consola y `--firewall`); `red::resolver` y `red::conectar_a_alguna`; Explorar con «Red local» y las pestañas «Públicos» y «Guardados» con PRONTO; el aviso «Se hace pasar por un servidor guardado» y «mismo nombre» de la red local; la casilla «Aparecer en la lista pública de servidores» apagada en Hostear (llega en 7); «Reportar» en Inicio con PRONTO; «Directorios» con PRONTO en Ajustes → Red. La carpeta src/directory/ existe y está vacía.

---

## 1. Lo que pide permiso o decisión del dueño

### Bibliotecas y descargas
Ninguna biblioteca nueva hace falta si se aceptan las recomendaciones de abajo.
- **Región por IP:** no usar una base de ubicaciones por IP (sería una descarga nueva y se equivoca seguido). **Recomiendo** que el dueño del servidor elija el país de una lista y escriba la ciudad si quiere.
- **Letras que se parecen** (para frenar nombres que imitan, por ejemplo una «о» rusa en vez de la «o»): no bajar la tabla entera de Unicode. **Recomiendo** una tabla propia y corta con las imitaciones más comunes (latín, cirílico, griego, números por letras), más `FoldStringW` de Windows (existe en XP) para sacar tildes y mayúsculas.

### Preguntas abiertas
1. **¿El directorio es un programa aparte o parte del relay?** **Recomiendo** un programa aparte, `ventrik_directorio.exe`, con el código que ya comparten (cuentas por IP, prueba de trabajo, prueba de puerto, registro, consola) sacado del relay a una biblioteca común. Así coincide con el diseño («cualquiera puede montar otro con el mismo programa») y una falla de uno no tira al otro.
2. **Puerto 7702.** **Recomiendo** dejarlo: TCP 7702 con TLS 1.3, sin UDP. Hay que reenviarlo a mano en el módem (UPnP pedido por Windows dura menos de 15 s en este módem), igual que el 7700 y el 7703.
3. **DNS dinámico gratis.** **Recomiendo**, en este orden: (a) si el módem trae DNS dinámico propio (muchos traen No-IP o DynDNS), usarlo: cero código nuestro; (b) si no, DuckDNS (gratis, sin confirmar cada mes como No-IP), actualizado por una tarea programada de Windows con `curl` (viene con Windows 10): tampoco es código de Ventrik. Hace falta que el dueño cree la cuenta con sus manos y nos pase solo el nombre elegido (el token queda en su PC, fuera del repositorio). (Reemplazado por docs/plan_lista_p2p.md, decisión del dueño, 2026-12-14: no hay directorio Oficial en la PC del dueño.)
4. **¿La PC del dueño hostea el directorio oficial ya en esta etapa?** **Recomiendo** que sí, porque la prueba a mano necesita un directorio de verdad en internet. El programa trae como «Oficial» el nombre de DNS dinámico más la huella del directorio (la huella va escrita en el programa: aunque alguien engañe al DNS, no puede hacerse pasar por el directorio). La clave del directorio necesita copia de respaldo: si se pierde, todos los programas necesitan una versión nueva. (Reemplazado por docs/plan_lista_p2p.md, decisión del dueño, 2026-12-14: no hay directorio Oficial en la PC del dueño.)
5. **¿Cómo se prueba sin otra PC?** Las pruebas automáticas corren todo en 127.0.0.1. Para la prueba a mano, la HP sale a internet por la zona Wi-Fi del celular. Este módem no deja que algo de la casa entre a la IP pública de la casa, así que **esta PC** se conecta a su propio directorio por una entrada local (127.0.0.1:7702 con la misma huella), y el directorio comprueba los servidores y relays de esta misma PC por 127.0.0.1 («direcciones propias» en su configuración). **Recomiendo** esta entrada local en vez de pedir otra PC.

### Cambios a docs/diseno.md (piden permiso; no se toca nada hasta que digas)
6. **Quién traduce los códigos cortos.** El diseño dice dos cosas: diseno.md:1090 «se le pregunta solo al relay» (así quedó en la etapa 6) y diseno.md:1078, 1146 y 1603 «lo resuelve el directorio / se pausan los enlaces cortos si el directorio está apagado». **Recomiendo** dejar los códigos cortos solo en el relay (ya anda) y corregir esas tres líneas.
7. **Dónde ve quien reportó el estado de su reporte.** El diseño dice Ajustes → Acerca de, que llega en la etapa 11. **Recomiendo** que en esta etapa se vea dentro de la misma ventana Reportar («Mis reportes»: número, tipo, estado), y que en la etapa 11 Acerca de muestre lo mismo.
8. **Qué guarda el directorio.** El diseño lista nombre, descripción, etiquetas, región, personas, acceso, huella y cómo conectarse, pero la captura de Explorar muestra también los canales con su gente, las reglas y el nivel de seguridad. **Recomiendo** que el servidor los mande en su anotación (con topes: 24 canales, reglas de 300 letras): así el programa no le habla al servidor antes de elegirlo y el servidor no ve la IP de quien solo mira la lista.
9. **Ping «a través del relay».** **Recomiendo** mostrar el ping al relay más la ida y vuelta relay ↔ servidor que el servidor ya mide (cada 60 s) y manda en su anotación, sin sumarle trabajo al relay.
10. **Ping directo.** Conectarse por TCP y cortar cuenta como falla en los topes por IP (diseno.md:730): a las 5 en un minuto, bloqueado. **Recomiendo** un paquete UDP de ping al puerto del servidor, que contesta con un paquete igual o más chico (nadie lo puede usar para amplificar un ataque) y con su propio tope por IP.
11. **La regla propia de las pruebas del directorio** (diseno.md:737 la deja pendiente). **Recomiendo** un saludo de prueba aparte (como el del relay) que no cuenta como falla, con un tope propio por IP de origen, y que el directorio no compruebe el mismo servidor más de una vez por minuto, lo pida quien lo pida.
12. **Favoritos y Guardados.** **Recomiendo** que la estrella de Explorar guarde el servidor (con la huella que publicó el directorio) en «Guardados», la misma lista que usa Inicio.
13. **Nombre de fábrica en la lista.** **Recomiendo** que un servidor llamado «Mi servidor» (en cualquier idioma) no pueda aparecer en la lista pública: Hostear pide cambiarlo antes de marcar la casilla.
14. **La lista entera o por partes.** **Recomiendo** bajarla entera (con tope de 2.000 servidores, unos 600 KB) y con número de versión: si no cambió, el directorio contesta «sin cambios» y no manda nada. La búsqueda y los filtros se hacen en la PC, sobre la copia guardada, así también andan con el directorio apagado.
15. **Cierre por error.** El diseño pide ofrecer el reporte la próxima vez que se abre. **Recomiendo** incluirlo (una marca de «cerró bien» en el disco), sin ningún envío automático.

---

## 2. Los pasos

Números que cambian: protocolo 12, base del servidor 11, programa.dat 14, base del directorio 1 (nueva).

Tamaño: chico = un pedido o un cambio masticado; medio = 3 a 6 pedidos; grande = más de 6 pedidos. Los pasos chicos no se parten (cada subagente arranca con su propio contexto y el reparto pesa más que el trabajo). En todas las tablas de tareas va además **un ejecutor Haiku low** que compila y corre las pruebas y devuelve solo un resumen.

Cómo se ejecuta (orden del dueño, 2026-11-27): toda la etapa corre en una sola sesión; cada tarea de las tablas es un subagente de esa sesión, con el modelo y el esfuerzo de la tabla (matriz de modelo y esfuerzo). No se abren sesiones nuevas por tarea.

### 7.0 El contrato (grande, delicado)
- **Qué trae:** todo lo que comparten el directorio, el servidor y el programa, escrito una sola vez:
  - mensajes nuevos del protocolo 12 (por el lector único de src/common/protocol, campos fijos little-endian): anotarse con desafío firmado y prueba de trabajo, comprobación del directorio, darse de baja, pedir la lista (con número de versión), la lista en partes, «sin cambios», mandar reporte, consultar el estado de un reporte, pedir prueba de puerto al directorio (reusa los de 103 a 106 del relay), y el ping UDP público;
  - la ficha pública con topes: nombre, descripción, categoría (lista cerrada: Shooters, MMO, Estrategia, Survival, Charla, Música), hasta 3 etiquetas, país (2 letras) y ciudad, personas y tope, acceso, nivel de seguridad, caminos (IP o solo relay), y canales y reglas si se aprueba la pregunta 8;
  - el enlace de un directorio (dirección + huella), como el del relay;
  - la base del servidor 11 (aparecer en la lista, directorios elegidos, descripción, categoría, etiquetas, región), programa.dat 14 (directorios agregados, favoritos), la base del directorio 1 (SQLite: reportes y nombres conocidos con su huella), y los dos archivos de caché del programa (lista guardada con fecha por directorio, reportes pendientes);
  - la función común que pliega texto para buscar y comparar (sin mayúsculas, sin tildes, letras parecidas).
- **Partes:** src/common/protocol, src/common (plegado de texto), src/server/base, src/client (programa.dat).
- **Despertares, hilos, cachés:** ninguno; solo se definen los formatos de las dos cachés (con tope y regla de descarte).
- **Datos de afuera:** todos los mensajes nuevos, el enlace de directorio, los dos archivos de caché y el plegado → fuzzing de cada lector.
- **Pruebas:** ida y vuelta de cada mensaje; cada campo con largo de más, de menos y en el borde; versiones viejas que se rechazan con aviso; migración de la base 10 a 11 y de programa.dat 13 a 14; plegado: «Escuadrón» = «escuadron», «Еscuadrón» con E rusa marcada como imitación.
- **Revisión con subagente:** sí (protocolo, cifrado y archivos).

| Tarea | Parte | Modelo y esfuerzo |
|---|---|---|
| Diseño del paso (números de mensajes, ficha, topes, bases) | 10 % | Opus xhigh |
| Filtro de diseño | 5 % | Opus high, subagente aparte del diseño |
| Pedidos y pruebas de src/common/protocol | 35 % | Sonnet high |
| Pedidos y pruebas de las bases (servidor 11, programa.dat 14, directorio 1) | 15 % | Sonnet high |
| Pedido y prueba del plegado de texto | 7 % | Sonnet medium |
| Fuzzing de los lectores nuevos | 8 % | Sonnet medium |
| Revisión de seguridad | 10 % | Opus xhigh |
| Arreglos de la revisión | 6 % | Sonnet high |
| docs/estado.md | 2 % | Haiku medium |

### 7.1 El programa del directorio (grande, delicado, red expuesta)
- **Qué trae:** `ventrik_directorio.exe` (moderna y clásica), con consola, registro con rotación, clave propia y su enlace al arrancar, `--firewall` para el 7702. Escucha TLS 1.3 en el 7702. Recibe anotaciones firmadas, comprueba que el servidor responda en su dirección (o por su relay) antes de listarlo, las vence si el servidor deja de anotarse, y sirve la lista con número de versión. Seguridad: tope de servidores por IP y por relay, prueba de trabajo cuando se llena, tope total de la lista (2.000), nombres que imitan a uno ya listado con otra huella se rechazan (gana el que estaba antes), «direcciones propias» para comprobar lo de su misma PC por 127.0.0.1. También ofrece «Probar desde internet» con las mismas reglas que el relay (solo prueba la IP de quien pide, y un tope por destino).
- **Partes:** src/directory (nuevo), src/relay (sacar lo común a una biblioteca, sin cambiar lo que hace), CMakeLists.txt.
- **Despertares, hilos, cachés:** la vuelta del directorio duerme hasta el próximo vencimiento (sin consulta periódica); la lista en memoria con tope; nombres conocidos en la base con tope y descarte de los que no se ven hace 30 días.
- **Datos de afuera:** todo lo que llega al 7702 → fuzzing (ya cubierto por los lectores de 7.0, más un fuzzing de la vuelta entera del directorio).
- **Pruebas:** anotar, comprobar, listar y vencer; anotación con firma ajena rechazada; servidor que no contesta no se lista; uno por relay no publica su IP; imitación rechazada; topes por IP; el relay sigue pasando todas sus pruebas después de sacar lo común.
- **Revisión con subagente:** sí.

| Tarea | Parte | Modelo y esfuerzo |
|---|---|---|
| Diseño del paso | 10 % | Opus xhigh |
| Filtro de diseño | 5 % | Opus high, subagente aparte del diseño |
| Pedidos y pruebas: sacar lo común del relay | 12 % | Sonnet high |
| Pedidos y pruebas de src/directory (anotar, comprobar, vencer, lista) | 30 % | Sonnet high |
| Pedidos y pruebas: topes, imitaciones y prueba de puerto | 12 % | Sonnet high |
| Fuzzing de la vuelta del directorio | 6 % | Sonnet medium |
| Textos de la consola (lang/) | 2 % | Haiku medium |
| Revisión de seguridad | 10 % | Opus xhigh |
| Arreglos de la revisión | 6 % | Sonnet high |
| docs/estado.md | 2 % | Haiku medium |

### 7.2 El servidor se anota (medio, delicado, red expuesta)
- **Qué trae:** la casilla «Aparecer en la lista pública de servidores» deja de estar apagada en Hostear y en «Configuración del servidor», con descripción, categoría, etiquetas, país y ciudad, y qué directorios (el Oficial marcado). El servidor se anota hacia afuera (no abre ningún puerto nuevo), contesta la comprobación del directorio con el saludo de prueba propio (pregunta 11), contesta el ping UDP público con su tope, y con el relay prendido se anota solo con el camino del relay. Si la comprobación falla, el dueño ve por qué («no se pudo comprobar desde internet: probá el relay»).
- **Partes:** src/server, src/client/ui/hostear, src/common/protocol/hostear.
- **Despertares:** la anotación va en la vuelta que ya hace el servidor (sin hilo): se renueva cada 5 minutos, y antes solo si cambió algo (personas, como mucho una vez por minuto). Si el directorio no contesta, espera cada vez más (1, 2, 4… hasta 30 minutos).
- **Datos de afuera:** las respuestas del directorio y el ping UDP → fuzzing.
- **Pruebas:** anotarse con relay prendido y apagado; **con el relay prendido no se abre UPnP por anotarse** (invariante); el relay marcado sin relays en la lista se anota con su IP; la comprobación del directorio no cuenta como falla en los topes por IP; el ping contesta igual o más chico; con el directorio apagado el servidor anda igual.
- **Revisión con subagente:** sí (protocolo).

| Tarea | Parte | Modelo y esfuerzo |
|---|---|---|
| Diseño del paso | 10 % | Opus xhigh |
| Filtro de diseño | 5 % | Opus high, subagente aparte del diseño |
| Pedidos y pruebas de src/server | 35 % | Sonnet high |
| Pedidos y pruebas de Hostear y Configuración del servidor | 20 % | Sonnet high |
| Fuzzing del ping UDP | 5 % | Sonnet medium |
| Textos (lang/) | 3 % | Haiku medium |
| Revisión de seguridad | 10 % | Opus xhigh |
| Arreglos de la revisión | 6 % | Sonnet high |
| docs/estado.md | 2 % | Haiku medium |

### 7.3 Explorar → Públicos y Guardados (grande)
- **Qué trae:** la pantalla de la captura. Al abrir «Públicos» baja la lista (o recibe «sin cambios») y la guarda con su fecha; con el directorio apagado muestra la última copia con «Lista del directorio Oficial, actualizada hace N». Búsqueda por nombre, IP o región sin mayúsculas ni tildes, con lo que coincide por nombre arriba y «coincidió por…»; filtros (categoría, región, con lugar libre, sin contraseña), orden (ping, personas, nombre), selector «Directorio». Ping solo de los que se ven, uno por vez y con pausas. Detalle a la derecha (ping, personas, región, dirección o «IP oculta (relay)», acceso, seguridad, canales, reglas, «Huella publicada por el directorio»). Estrella → Guardados. «Guardados» deja de tener PRONTO y conecta sin directorio. Si un servidor guardado tiene otra huella, vale la guardada y se marca «Se hace pasar por un servidor guardado». Si el mismo servidor (misma huella) aparece en la red local, conecta por la red local.
- **Partes:** src/client (descarga, caché, ping), src/client/ui/explorar.
- **Despertares, cachés:** la lista se baja al abrir y cada 5 minutos solo con la pantalla abierta; el ping, una consulta cada 200 ms solo con la lista a la vista y solo de los visibles, y se para al salir; la caché en disco con tope (2.000 fichas por directorio) y se reemplaza entera.
- **Datos de afuera:** la lista del directorio, la caché en disco y las respuestas de ping → fuzzing.
- **Pruebas:** banco sin ventana de la pantalla nueva (consumo); lista con el directorio apagado; búsqueda «escuadron» encuentra «Escuadrón»; huella distinta a la guardada bloquea; misma huella en la red local conecta por la red local; el ping no pasa de uno cada 200 ms y se para fuera de la pantalla; clic real en Conectar y en la estrella.

| Tarea | Parte | Modelo y esfuerzo |
|---|---|---|
| Diseño del paso | 10 % | Opus high |
| Filtro de diseño | 5 % | Opus high, subagente aparte del diseño |
| Pedidos y pruebas de src/client (lista, caché, ping) | 25 % | Sonnet high |
| Pedidos y pruebas de la pantalla Explorar (Públicos, detalle, Guardados) | 30 % | Sonnet high |
| Fuzzing de la lista y la caché | 6 % | Sonnet medium |
| Textos (lang/) | 4 % | Haiku medium |
| Revisión de seguridad | 10 % | Opus xhigh |
| Arreglos de la revisión | 6 % | Sonnet high |
| docs/estado.md | 2 % | Haiku medium |

### 7.4 Ajustes → Red → Directorios y la prueba por el directorio (chico; no se parte)
- **Qué trae:** «Directorios» deja de tener PRONTO: el Oficial (se puede apagar, no borrar), agregar otro con su enlace y quitarlo (el Oficial se saca: docs/plan_lista_p2p.md, 2026-12-14). «Probar desde internet» usa el directorio cuando no hay relay en la lista; con el relay marcado sigue sin abrir UPnP (invariante).
- **Partes:** src/client/ui/ajustes, src/client/probar_desde_internet.
- **Datos de afuera:** el enlace pegado (lector de 7.0, ya con fuzzing).
- **Pruebas:** agregar, quitar, enlace roto rechazado; la prueba de afuera por el directorio con el relay marcado no abre UPnP.
- **Un solo subagente** Sonnet high con su ejecutor; revisión Opus high al final (5 %).

### 7.5 Reportes y buzón (grande, red expuesta)
- **Qué trae:**
  - En el programa: «Reportar» en Inicio deja de tener PRONTO y abre «Ayudá a mejorar Ventrik» sin la casilla de captura (llega en la etapa 10): «Algo anda mal» o «Tengo una idea», el texto, «Datos técnicos» con «Ver exactamente qué se envía» (versión, moderna o clásica, Windows, procesador, memoria y las últimas 200 líneas del registro, limpias de nombres, IP, mensajes y contraseñas), «Cómo responderte (opcional)», «Copiar para GitHub» y «Enviar». Si el buzón está apagado queda guardado y se manda solo después. «Mis reportes» con el estado (pregunta 7). Si el programa se cerró por un error, la próxima vez ofrece reportarlo.
  - En el directorio: el buzón guarda cada reporte con número (R-0001…), tipo, versión y estado (nuevo, visto, resuelto); la consola los lista, los muestra y los marca; al marcar «resuelto» se borra el contacto. Tope por hora y por IP (la IP no se guarda con el reporte), tope de tamaño, tope total en disco con descarte de los resueltos más viejos.
- **Partes:** src/client, src/client/ui (ventana nueva), src/directory.
- **Despertares, cachés:** los pendientes se reintentan al abrir el programa y después cada vez más espaciado (30 minutos, 1 h, 2 h… hasta 12 h), sin hilo nuevo; el estado se consulta solo al abrir «Mis reportes»; el archivo de pendientes con tope (20) y descarte del más viejo.
- **Datos de afuera:** el reporte en el directorio, la respuesta de estado en el programa y el archivo de pendientes → fuzzing.
- **Pruebas:** la limpieza del registro (una línea con una IP, un nombre y una contraseña sale limpia); lo que se envía es igual a lo que muestra «Ver exactamente qué se envía»; pendiente que sale solo al volver el buzón; topes del buzón; contacto borrado al resolver; banco sin ventana de la pantalla nueva.
- **Revisión con subagente:** sí (protocolo y archivos).

| Tarea | Parte | Modelo y esfuerzo |
|---|---|---|
| Diseño del paso | 10 % | Opus xhigh |
| Filtro de diseño | 5 % | Opus high, subagente aparte del diseño |
| Pedidos y pruebas del buzón (src/directory) | 20 % | Sonnet high |
| Pedidos y pruebas del programa (armar, limpiar, pendientes, estado, cierre por error) | 22 % | Sonnet high |
| Pedidos y pruebas de la ventana Reportar | 12 % | Sonnet high |
| Fuzzing | 6 % | Sonnet medium |
| Textos (lang/) | 5 % | Haiku medium |
| Revisión de seguridad | 10 % | Opus xhigh |
| Arreglos de la revisión | 6 % | Sonnet high |
| docs/estado.md | 2 % | Haiku medium |

### 7.6 El directorio oficial en esta PC (chico; no se parte)
- **Reemplazado por docs/plan_lista_p2p.md (decisión del dueño, 2026-12-14).** Lo que sigue queda como historia.
- **Qué trae:** el directorio corriendo en esta PC con su clave respaldada, la regla del firewall, el DNS dinámico andando (pregunta 3), el enlace Oficial escrito en el programa, la entrada local (127.0.0.1) para esta PC y las «direcciones propias» del directorio. Casi todo es configuración; el código es un cambio masticado (el enlace Oficial).
- **Necesita las manos del dueño:** crear la cuenta del DNS dinámico (o activarlo en el módem) y reenviar el 7702 TCP en el módem.
- **Pruebas:** la HP por la zona Wi-Fi del celular ve el directorio por su nombre (se hace en la tanda final; antes se comprueba desde esta PC que el nombre apunta a la IP pública, sin escribirla en ningún documento).
- **Un solo subagente** Sonnet medium con su ejecutor.

### 7.7 Ataques y estrés contra el directorio (medio)
- **Qué trae:** pruebas nuevas en tests/prueba_estres.cpp, con un programa canario que tiene que seguir viendo la lista y un servidor canario que tiene que seguir listado:
  - anotaciones falsas en masa (miles de claves nuevas, mismo IP y varios relays);
  - nombres que imitan (tildes, mayúsculas, letras rusas o griegas, ceros por letras «O»);
  - reportes en masa y reportes gigantes;
  - pruebas de puerto en masa contra un tercero (no tienen que salir más de las del tope);
  - pedidos de lista en masa y conexiones a medias al 7702;
  - comprobaciones del directorio en masa contra un servidor (no lo tienen que hacer bloquear al directorio);
  - pings UDP falsificados (el servidor no contesta más grande de lo que recibe);
  - todo también con el directorio en la clásica, y las cuatro combinaciones de programa y servidor.
- **Partes:** tests/, y arreglos donde fallen (por combos).

| Tarea | Parte | Modelo y esfuerzo |
|---|---|---|
| Diseño de los ataques | 10 % | Opus high |
| Pedidos de las pruebas de estrés | 45 % | Sonnet high |
| Arreglos de lo que caiga | 25 % | Sonnet high |
| Revisión | 10 % | Opus xhigh |
| docs/estado.md | 2 % | Haiku medium |

### 7.8 Cierre (medio)
tools\check.ps1 completo; fuzzing de 10 minutos (lo leído de afuera es mucho en esta etapa); revisión de toda la etapa con un subagente que no escribió el código (Opus xhigh) y sus arreglos (Sonnet high); docs al día (estado, historial, diseno con los cambios aprobados, invariantes, optimizacion con los despertares nuevos); build\para_xp; servidor de prueba reiniciado (cambia el protocolo) y el directorio de esta PC andando; después, la tanda a mano.

### Tamaño de cada paso

| Paso | Tamaño | ¿Se parte? |
|---|---|---|
| 7.0 Contrato | grande | sí |
| 7.1 Programa del directorio | grande | sí |
| 7.2 El servidor se anota | medio | sí |
| 7.3 Explorar | grande | sí |
| 7.4 Ajustes → Directorios | chico | no |
| 7.5 Reportes y buzón | grande | sí |
| 7.6 Directorio oficial en esta PC (reemplazado por docs/plan_lista_p2p.md, 2026-12-14) | chico | no |
| 7.7 Ataques y estrés | medio | sí |
| 7.8 Cierre | medio | sí (revisión y arreglos aparte) |

---

## 3. Filtro de diseño anticipado (fallas que ya se ven venir)

Cada falla de esta tabla, si se confirma en el filtro de su paso, va a docs/invariantes.md con una prueba que falle si se rompe.

| Lo nuevo | Relay prendido | Relay apagado | UPnP | Firewall | NAT / CGNAT | Red local (misma casa) | XP | Directorio apagado |
|---|---|---|---|---|---|---|---|---|
| Anotarse en el directorio | Solo el camino del relay, sin IP. **No abre UPnP para anotarse** (invariante) | Con IP y puerto; el relay marcado sin relays cuenta como apagado | Anotarse nunca abre puertos; si UPnP está marcado, lo abre lo de siempre y no la lista | Sale hacia afuera: no pide regla | Con CGNAT sin relay la comprobación falla: decirlo claro y sugerir el relay | — | El servidor de la HP se anota igual (un núcleo: la anotación no tiene que pesar) | Reintenta cada vez más espaciado; el servidor anda igual |
| Comprobación del directorio | Va por el relay; si el directorio y el relay están en la misma PC, por 127.0.0.1 («direcciones propias»), si no falla (el módem no deja entrar a la IP pública desde la casa) | Va a la IP pública; mismo problema si el servidor está en la casa del directorio | Si UPnP dura menos de 15 s (este módem), la comprobación falla al rato: el servidor sale de la lista. Con este módem, reenviar a mano | Usa el puerto que ya tiene regla | — | Ver relay prendido | — | — |
| Topes por IP del servidor | Las pruebas llegan desde la IP del directorio: sin regla propia, el directorio queda bloqueado y el servidor sale de la lista (pregunta 11) | Igual | — | — | Muchos usuarios detrás de un CGNAT comparten IP: el tope de pings no los tiene que bloquear para conectarse | — | — | — |
| Ping UDP público | Al relay más relay ↔ servidor | Al puerto del servidor; contesta igual o más chico | — | El servidor ya tiene regla UDP en su puerto | Con CGNAT del lado del servidor no llega: mostrar «—», no reintentar seguido | Desde la casa a la IP pública no anda: si hay misma huella en la red local, ping y conexión por la red local | Contesta en la vuelta que ya existe | No depende del directorio |
| Conectar desde Públicos | Por el relay con la huella publicada | Directo | — | — | — | **Desde la casa, la IP pública no anda:** usar la red local si está la misma huella | — | Guardados y la copia vieja conectan igual |
| Lista guardada (caché) | — | — | — | — | — | — | Archivo con tope; XP con disco lento: no reescribir si no cambió | Se muestra con su fecha |
| Probar desde internet por el directorio | **Con el relay marcado no abre UPnP** (invariante) | Puede abrir el puerto un momento, como hoy | Mismo tope que el relay | — | Con CGNAT falla: el mensaje de siempre | Las pruebas de la casa a la casa fallan: el directorio prueba desde afuera o lo dice | — | No disponible; el servidor anda igual |
| Reportes | — | — | — | Salen hacia afuera | Tope por IP: detrás de un CGNAT varios comparten el tope (aceptado) | — | TLS 1.3 con Mbed TLS ya anda en XP | Esperan en la PC, reintento espaciado |
| Directorio en esta PC (7702) | Convive con el relay (7703) y el servidor (7700) sin pisar puertos | — | El 7702 se reenvía a mano: no por UPnP | `--firewall` propio | — | Esta PC entra por 127.0.0.1; la HP solo por la zona Wi-Fi del celular | El directorio compila en la clásica | — |
| DNS dinámico | — | — | — | — | Si la IP cambia, unos minutos sin directorio: la caché cubre | El nombre apunta a la IP pública: desde la casa no anda (por eso la entrada local) | `getaddrinfo` existe en XP | — |
| Nombres que imitan | — | — | — | — | — | El aviso de la red local y el de la lista tienen que decir lo mismo y bloquear igual | `FoldStringW` existe en XP | — |
| Directorios de terceros | — | — | — | — | — | — | — | Un directorio ajeno puede listar falsos: la huella guardada manda y se ve de qué directorio vino |

---

## 4. La tanda a mano final (una sola, al final)

Antes, sin tus manos: el directorio, el relay y el servidor de prueba andando en esta PC, el servidor de prueba anotado en la lista, y build\para_xp listo en la HP. Los textos exactos de cada botón se confirman al cerrar la etapa.

1. **HP (XP), conectada a la zona Wi-Fi del celular.** Abrí Ventrik → en Inicio, «Explorar» → pestaña «Públicos». Tiene que aparecer el servidor de prueba. Tocá la estrella al lado de «Conectar» y después «Conectar»: tenés que entrar. Salí del servidor.
2. **Esta PC.** Me avisás y yo apago el directorio (no tenés que tocar nada).
3. **HP.** «Explorar» → «Públicos»: tiene que verse la lista de antes con «actualizada hace …». Pestaña «Guardados» → el servidor de prueba → «Conectar»: tenés que entrar igual.
4. **HP.** En Inicio, «Reportar» → «Algo anda mal» → escribí «prueba» → «Enviar»: tiene que decir que quedó guardado para enviar después. Cerrá Ventrik.
5. **Esta PC.** Yo prendo el directorio. **HP:** abrí Ventrik de nuevo; yo miro en el registro del directorio que llegó el reporte.
