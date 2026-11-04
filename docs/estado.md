# Ventrik — Estado del trabajo

Para retomar sin perder contexto. Se lee al empezar (no se carga solo con CLAUDE.md) y se actualiza al cerrar cada paso. Al cerrar una etapa, el detalle de sus pasos pasa a docs/historial.md y acá queda una línea. Las decisiones técnicas están en docs/decisiones.md.
Última actualización: 2026-11-04, con la etapa 5 frenada por el dueño para bajar el gasto de tokens.

## Dónde estamos

- **Etapas 0 a 4: cerradas y subidas a GitHub** (la 4 hasta b6ace8d). El detalle de cada paso está en docs/historial.md.
- **Etapa 5 (archivos y antivirus): plan aprobado (2026-10-30).** Un subagente revisó la seguridad del plan antes de aprobarlo (7 fallas graves y 17 medias); sus arreglos están metidos en cada paso. Termina con la prueba del plan: subir el archivo de prueba EICAR y ver que se bloquea. Programa 0.6.0, protocolo 10, base del servidor versión 8.
  - **Lo que aprobó el dueño con el plan** (cambia lo que decía docs/diseno.md):
    - 7-Zip como programa aparte, igual que ClamAV (LGPL, con la regla de unRAR), para "Enviar archivo con contraseña";
    - huellas SHA-256 fijas dentro de `ventrik.exe` y `ventrik_servidor.exe` para los archivos de ClamAV y de 7-Zip, en vez de firma digital con clave propia. La base de virus se sigue verificando con la firma de ClamAV. Cada versión nueva de ClamAV pide una versión nueva de Ventrik (tarea fija: sacarla dentro de los 4 meses, antes de que ClamAV bloquee la vieja);
    - ClamAV 1.4.6 (soporte largo) en la moderna y la 1.5.2 "legacy x86" de Netfarm en la clásica, porque es lo único que corre en XP; corre en la caja y en XP casi solo revisa los comprimidos propios. Su freshclam no puede bajar la base en XP: la clásica se la pide al servidor;
    - bajar `clamav-1.4.6.win.x64.zip` (con su firma PGP), `clamav-1.5.2-legacy-x86.7z`, `7z2605-x64.exe`, `7z2605.exe`, `7zr.exe` y la base oficial con freshclam. Nada se instala ni se sube a GitHub: va a `build\externos` por `tools\externos.ps1`.
  - **Cómo funciona:**
    - **mandar:** el clip abre el selector de Windows y aparece la tarjeta con su progreso y "Cancelar";
    - **en el servidor:** el archivo queda en cuarentena ("Analizando"); limpio se publica; con algo, se borra, quien lo subió ve "El antivirus lo bloqueó" y los admins reciben un aviso de seguridad. Si no se pudo analizar, vale lo que eligió el dueño ("No publicar" o "Sin analizar"). Sin antivirus (Básico, el de fábrica) todo sale marcado "Sin analizar";
    - **bajar:** botón "Descargar", o solo si es chico, de un tipo inofensivo, ya analizado y llega mientras mirás ese chat. Va a Descargas\Ventrik y se retoma si se corta. Abrir un programa siempre pide confirmación;
    - **comprimido con contraseña:** tu PC lo abre en una carpeta temporal, lo revisa con su ClamAV, lo manda y borra todo; la contraseña no sale de tu PC. En el chat: "Con contraseña: lo analizó quien lo envió". En Máximo se rechazan;
    - **la voz primero:** los archivos se frenan solos si la voz se atrasa;
    - **Hostear, paso 5** y **Ajustes → Descargas**, como en las capturas.
  - **Decisiones** (se anotan en docs/diseno.md en el paso que las usa):
    - **cómo viajan:** una segunda conexión TLS solo para archivos, a la misma dirección, con un pase de un solo uso que da la primera; se cierra a los 30 s sin uso, al cerrarse la primera o al echar a la persona. Pedazos de 60 KiB directo al disco; se retoma desde el último pedazo confirmado. Huella SHA-256 que calcula quien sube y comprueban el servidor y quien baja;
    - **la voz primero sin poder engañarlo:** el servidor mide la demora de todas las conexiones de control (los pings) y, si sube mientras pasan archivos, frena todos los archivos a la vez. Búferes chicos y fijos en las conexiones de archivos. El dueño puede poner además un tope fijo ("Automático" de fábrica);
    - **en el disco del servidor:** nombre al azar dentro de una subcarpeta propia con su marca y permisos solo para el dueño; nunca borra nada que no tenga esa forma de nombre. Con "Cifrar el historial y los archivos guardados", cada pedazo va con AES-256-GCM y una clave por archivo de la bóveda (etiqueta `ventrik archivos v1`); nombre, tipo y huella sellados; queda en claro solo el tamaño. Mientras ClamAV lo analiza (y mientras espera turno), está en claro en la carpeta de análisis;
    - **el tipo real:** un programa con nombre de otra cosa recibe la extensión real (`foto.jpg.exe`). No se aceptan ni se guardan `.lnk`, `.url`, `.pif`, `.scf`, `.library-ms` y parecidos, `desktop.ini` ni `autorun.inf`;
    - **topes de fábrica** (después se ajustan en la netbook; el modo limitado de la etapa 11 usa otros): tamaño máximo por archivo a elección del dueño (25 MB, 100 MB, 500 MB de fábrica, 1 GB o 2 GB); por persona 1 subida y 2 bajadas a la vez, 2 subidas a medias, 30 subidas empezadas por hora y 5 GB guardados (menos para identidades de menos de un día); por IP 2 subidas y 4 bajadas a la vez; por servidor 8 subidas y 16 bajadas a la vez, y lo guardado no pasa del 10 % del disco ni de 20 GB; deja de aceptar si al disco le quedarían menos de 2 GB; al aceptar una subida se reserva su tamaño entero;
    - **cuánto se guardan:** como los mensajes (siempre, 30 o 7 días). Con "No guardar el historial" un archivo queda 24 horas y se borra con su tarjeta. El `.vkservidor` no lleva los archivos: exportar avisa qué carpeta copiar; si falta un archivo, su tarjeta dice "Ya no está en el servidor";
    - **ClamAV:** en una caja (token restringido, nivel de integridad bajo desde Vista, Job con un solo proceso, sin ventanas, techo de memoria y cierre si Ventrik se cierra); si la caja no se arma, no se analiza. Antes de cada análisis se comprueban las huellas, que no sobre ningún archivo, y se dejan trabados. Nunca da por limpio lo que no revisó entero (topes, encriptados escondidos o un archivo sin resultado cuentan como "no se pudo analizar"). Un `clamscan` por tanda, con prioridad baja y como mucho 12 cargas de la base por hora. Antes de abrirlo, 1,5 GB libres (espera hasta 10 minutos); en una PC de un núcleo no se analiza mientras haya alguien en la voz (espera hasta una hora). Base: solo `.cvd` enteros firmados por ClamAV, freshclam una vez por día (a las 48 h igual), de más de 7 días Hostear avisa y de más de 30 no se usa. Rutas solo en letras comunes (ClamAV en XP no abre tildes ni ñ). Si el antivirus de Windows del servidor lo ataja primero, cuenta como bloqueado ("Lo bloqueó el antivirus de Windows"). Avisos sin el nombre de la firma para quien subió; a los admins con el nombre, juntados por persona; 3 bloqueos en una hora dejan a esa persona sin subir 24 horas;
    - **comprimidos con contraseña en tu PC:** la cabecera y `7z l` dicen qué está cifrado; la contraseña va a 7-Zip por un caño, nunca en la línea de comandos; contra bombas, nada de más de 4 GB o 10.000 archivos según la lista, espacio libre exigido y corte si el disco baja de más; después de abrir se comprueba que esté exactamente lo de la lista, sin enlaces; el comprimido queda trabado hasta que termina de subirse; la carpeta temporal se borra siempre;
    - **tu PC al bajar y abrir:** no le cree al servidor para nada de seguridad. De fábrica se baja solo hasta 10 MB en la moderna y nada en la clásica, con tope de 200 MB por día por servidor. Se guarda como lo bajado de internet (marca de Windows y aviso a su antivirus), como `.parte` hasta comprobar la huella, y si ya existe queda `nombre (2).ext`. La tarjeta muestra la extensión final aparte. Suena "Terminó de bajar un archivo";
    - **Hostear:** paso 5 "Chat y archivos" como Hostear-5.png (el antivirus pasa del paso 4 al 5). "Guardar historial" sigue de fábrica en "Siempre" (la captura dice 30 días; manda lo decidido acá). La carpeta de archivos se elige al crear el servidor, no acepta carpetas de red, avisa si es pendrive, FAT32 u OneDrive y después no se cambia; al importar vuelve a la de fábrica. Sin memoria para ClamAV, o en XP, el paso 5 lo dice;
    - **fuera de esta etapa:** miniaturas, imágenes en el chat y stickers (etapa 10); modo servidor limitado e instalador con ClamAV (11); permisos por rol para subir (9; hasta entonces sube el que puede escribir en ese canal); archivos entre amigos (14); arrastrar y soltar (no está en ninguna captura).
  - **Pasos** (todos delicados; cada uno se cierra con `check.ps1` en TODO OK y un commit local):
    - 5.0 el contrato: protocolo 10, mensajes, base 8, piezas compartidas, descargas;
    - 5.1 el servidor guarda y pasa archivos;
    - 5.2 el programa manda y baja: tarjetas, clip y Ajustes → Descargas;
    - 5.3 ClamAV, su caja y la base de virus;
    - 5.4 comprimidos con contraseña y 7-Zip;
    - 5.5 Hostear, paso 5, y Configuración del servidor;
    - 5.6 ataques, estrés y las cuatro combinaciones con archivos;
    - 5.7 cierre: fuzzing de 10 minutos, revisión de toda la etapa con un subagente que no escribió el código, docs, `build\para_xp` con ClamAV de Netfarm y 7-Zip, el servidor de prueba en protocolo 10 con antivirus, y la tanda a mano. La etapa vale solo si ClamAV real atajó algo en esa misma compilación.
  - **Tanda a mano (resumen):** mandar un archivo grande desde la PC hablando con la HP (la voz no se atrasa y la HP lo baja); cortar el wifi de la HP en medio de una bajada (sigue donde quedó); EICAR desde la HP con `eicar.bat` (se bloquea, la HP ve el aviso y al dueño le llega el aviso de seguridad); un comprimido con contraseña desde la PC; bajar un `.exe` y abrirlo (pide confirmación).
  - **Cómo se trabaja:** del 2026-10-31 al 2026-11-03 el código lo escribieron las herramientas de OmniRoute (lo que se aprendió está en el detalle del 5.0, en docs/historial.md). Desde el 2026-11-04 (decisión del dueño) el código de `src/` sale de los combos de OmniRoute con `tools/combo_cycle.py` y entra solo con `tools/promover.py` (docs/combos.md): Claude y sus agentes (cada uno con la skill token-saver) escriben el pedido y la prueba, revisan el candidato y lo promueven. Probado el 2026-11-04 con el arreglo de `Sesion::huella_`: pasó en la primera vuelta en 5,5 minutos (T2-A deepseek-v4-flash, T2-B mimo-v2.5, T2-C xing4.0-29b) más 2 de la promoción. El bloqueo de `src/` para Claude (deny + `tools/hooks/guardia_codigo.py`) espera el visto bueno del dueño.
- **Etapa 5: dónde quedó (2026-11-04).** Hechos y juntos en main (local, sin push): los pasos 5.0 a 5.6, la primera ronda de arreglos de la revisión (H antivirus, I servidor, J programa), `tools/eicar.bat`, la segunda ronda (K antivirus y caja, L servidor y programa) y los arreglos de las revisiones cortas de K (agente M) y de L (agente N), cada uno con check.ps1 en TODO OK. Falta: los arreglos de la revisión de M (agente O: la caja que deja `tmp` imborrable con una DACL propia, la limpieza de 7-Zip con la identidad de Ventrik, la etiqueta Low sin propagar y pruebas que no corren en XP), check.ps1 con la PC sola, fuzzing de 10 minutos, el servidor de prueba con antivirus, confirmar que ClamAV real atajó la firma propia y la tanda a mano.
  - **Decisión del freno de la voz (2026-11-04):** el servidor cuenta una sola demora por IP (la más baja de cada una) y toma la mediana; con cantidad par, la de arriba de las dos del medio. Con dos en la voz frena si se atrasa cualquiera (protege al que baja un archivo grande, que es la prueba a mano), y uno con muchas conexiones desde una IP cuenta una vez. Sigue siendo "Automático (frena si la voz se atrasa)".
  - **Hilos, cachés y despertares de la segunda ronda:** ningún hilo ni caché nuevo. La espera del candado de la base, cuando tiene corte, se despierta cada 250 ms (sin corte espera de una vez); el hilo de archivos, solo mientras calcula una huella grande y otra transferencia necesita la red, hace un `select` sin espera por cada MiB; hasta 1 MiB más de memoria mientras dura esa huella; cada corrida de la caja crea su propio escritorio y lo cierra al terminar.
  - El detalle de cada paso y de cada ronda de arreglos está en docs/historial.md ("Etapa 5 (detalle por paso)").

## Ramas y repositorio

- **main:** pública en GitHub (brunogamer42-cmd/ventrik). La acción `.github/workflows/compilar.yml` corre `tools\check.ps1 -SoloModerna` en `windows-2022`; windows-2025 ya trae solo VS 2026 y no sirve. windows-2022 trae el componente de AddressSanitizer.
- **prueba-de-voz:** solo local, **no subir nunca** (el plan dice que la prueba de voz no se publica). Tiene:
  - `ventrik_eco.exe`: eco local, con `--registro`, `--banco`, `--sistema` y `--complejidad`;
  - `ventrik_red.exe`: voz por UDP en la red local;
  - el puente WinMM para XP, el motor de voz, el buffer de red y el paquete provisorio, en `src/prueba_voz/`.

  En las etapas 2 y 3 se porta lo que sirva a main, con sus marcas VENTRIK_PENDIENTE.
- Identidad de Git solo para este proyecto: Bruno Serenelli <225036956+brunogamer42-cmd@users.noreply.github.com>.

## Equipos y herramientas

- **PC de trabajo:** Windows 10 Pro 64 bits, Intel Xeon E5-2690 v4. Sin parlantes, con auriculares. IP en la red local: 192.168.0.153 (por DHCP, puede cambiar). La red es "Privada".
- **HP 2133 (netbook de referencia):** Windows XP SP3, VIA C7-M 1,2 GHz, un núcleo. En la red local: 192.168.0.42 (por DHCP). El dueño prueba ahí copiando `build\para_xp` con un pendrive (`H:\para_xp\`), y los archivos que deja (`resultado.txt`, `opus_complejidad.txt`, `registro_eco.csv`) se leen desde `H:\para_xp\`.
- **Visual Studio:** las Build Tools 2022 que instaló Applio, en `C:\ApplioV3.0.5\bin\build_tools`, con v143, v141, v141_xp, el SDK 7.1A, AddressSanitizer y CMake 3.31 adentro (no está en el PATH: check.ps1 lo encuentra con vswhere).
- **GitHub CLI:** `C:\Program Files\GitHub CLI\gh.exe`, con sesión iniciada. El modo automático de permisos bloqueó crear el repositorio público; lo creó el dueño.
- **VirtualBox** está instalado, sin máquinas.

## Cómo se trabaja

- `tools\check.ps1`, con la opción `-SoloModerna` para GitHub:
  - compila las dos versiones y corre las pruebas;
  - revisa cada `.exe` (`ventrik`, `ventrik_servidor`, `ventrik_pruebas`): /MT, DEP, ASLR, CFG, la marca 0x800 de DLL (también en la clásica), y en la clásica SafeSEH, XP 5.01, DLL que XP tiene y funciones que XP no tiene;
  - abre y cierra la ventana;
  - levanta servidor y programa reales en las cuatro combinaciones de versiones (paso 2.6), con sus carpetas en `build\combinaciones` y sus registros en `build\registros\combinacion-*.txt`;
  - estresa y ataca el servidor (paso 2.7): el moderno y el clásico siempre, y en la PC (no con `-SoloModerna`) compila y ataca también el de AddressSanitizer (`asan64`); registros en `build\registros\estres-*.txt`;
  - revisa que third_party no cambió (`tools\huellas_terceros.ps1`, `third_party\HUELLAS.txt`);
  - compila los fuzzers y los corre 30 segundos;
  - deja `build\para_xp` para la XP (con `ventrik_servidor.exe`);
  - lista los VENTRIK_PENDIENTE.
- **Servidor:** `ventrik_servidor.exe [--carpeta <carpeta>] [--puerto <número>] [--local] [--huella] [--nombre "<nombre>"] [--contrasena] [--contrasena-arranque] [--cifrar-historial si|no] [--segundo-paso nadie|admins|todos] [--quitar-segundo-paso <identidad corta>] [--permitir-segundo-paso <identidad corta>] [--nuevo-codigo-dueno] [--liberar-nombre "<nombre>"] [--exportar <archivo>] [--importar <archivo>] [--cambiar-clave] [--crear] [--sin-consola]`. Los datos quedan en `%APPDATA%\Ventrik\Servidor` si no se dice otra carpeta.
  - **Para probar:**
    - `--huella` muestra la huella y termina sin abrir el puerto, así no salta el aviso del firewall;
    - `--local` escucha solo en 127.0.0.1 y no limita las identidades nuevas: es para las pruebas, que así no despiertan el aviso del firewall.
  - **Nombre y dueño:**
    - `--nombre` cambia el nombre del servidor (de 1 a 32 caracteres);
    - `--nuevo-codigo-dueno` saca al dueño y hace un código nuevo para reclamarlo (por ejemplo, si le robaron la identidad);
    - `--liberar-nombre` suelta a mano el nombre de alguien que no es el dueño.
  - **Contraseñas y cifrado.** Las contraseñas se piden sin mostrarlas, y dos veces al ponerlas:
    - `--contrasena` pone la contraseña del servidor, que escriben las identidades nuevas (vacía la quita);
    - `--contrasena-arranque` pone la contraseña que el servidor pide cada vez que arranca y que protege su bóveda (8 letras como mínimo; vacía la quita). Si se pierde, el servidor solo se recupera con su respaldo;
    - `--cifrar-historial si|no` cifra el historial guardado, también los mensajes viejos, o lo vuelve a guardar como texto.
  - **Segundo paso:** `--segundo-paso` elige a quién se le pide (nadie, admins o todos). `--quitar-segundo-paso` lo borra de una identidad (por ejemplo, si el dueño perdió el celular). `--permitir-segundo-paso` deja que esa identidad lo active desde cualquiera de los equipos con que ya entró. La identidad corta son los 16 caracteres de la huella, como `CTBC-P44I-2FC4-QX7M`.
  - **Respaldo y mudanza** (terminan sin abrir el puerto; ver "Respaldo del servidor" en las decisiones técnicas):
    - `--exportar <archivo>` guarda el respaldo `.vkservidor` y anda con el servidor prendido;
    - `--importar <archivo>` arma un servidor en una carpeta vacía;
    - `--cambiar-clave` hace una clave nueva firmada con la actual, que se usa desde el próximo arranque.
  - **Para Hostear:** `--crear` arma un servidor nuevo en una carpeta vacía con lo que le pasa Ventrik por su entrada. `--sin-consola` escribe lo que pasa en `registro.txt` y lee las contraseñas de su entrada. Códigos de salida: 0 bien, 1 error, 2 uso, 3 contraseña de arranque, 4 ya anda, 5 datos rotos, 6 carpeta ocupada y 7 contraseña del archivo.
  - Abrir el puerto en todas las placas (0.0.0.0) hace que el firewall de Windows pregunte la primera vez: eso lo tiene que contestar el dueño. Las pruebas escuchan solo en 127.0.0.1 y no preguntan.
  - Servidor de prueba para el dueño: `build\servidor_de_prueba` (huella `JAUB-ASLN-E5PH-PVU4-5WJN-F457-46BH-IJMD-DFBK-PKGW-Q5YJ-6LF7-63EA`). Si cambia el protocolo, hay que reiniciarlo con el .exe nuevo antes de su prueba.
- **Servidor, archivos de datos** (en la carpeta del servidor):
  - `ventrik.db`: SQLite con canales, mensajes, usuarios y configuración. Mientras anda tiene al lado `-wal` y `-shm`;
  - `boveda.dat` y `clave_servidor.dat`: la bóveda y la clave del servidor cifrada con ella. `cadena_de_claves.dat` aparece al cambiar la clave. `clave_servidor.der` solo existe en un servidor viejo hasta que se convierte, y `clave_servidor.nueva` y `clave_servidor.anterior` solo durante un cambio de clave;
  - `codigo_dueno.txt`: se crea al arrancar por primera vez sin dueño y se muestra en la consola. No existe en los servidores que crea Hostear, que ya tienen dueño;
  - `publico.dat` (huella, puerto y nombre, que escribe el servidor al arrancar) y `exportada.dat` (que escribe el programa);
  - `registro.txt` y `registro.txt.anterior`, con `--sin-consola`, y `exportando.db` e `importando.db`, solo mientras se exporta o se importa.
- **Programa:** `ventrik.exe` abre la ventana. Los servidores a los que se entró quedan en `%APPDATA%\Ventrik\Programa\programa.dat` (sin el código de dueño). `ventrik.exe --entrar <ip[:puerto]> <huella> <nombre> [--dueno <código>]` abre la ventana y entra directo: es para las pruebas (los `.bat` y la del paso 2.6). `--carpeta <carpeta>` guarda `programa.dat` ahí en vez de en %APPDATA% (la usa la prueba del 2.6 para no tocar la lista del dueño); el código de dueño en la línea de comandos queda solo para pruebas hasta las identidades de la etapa 4. Los `.bat` de `build\para_xp` para probar contra la PC no van a git porque llevan la IP. `ventrik.exe --registro <archivo>` (o `registro.bat`, que check.ps1 deja en `build\para_xp`) anota una línea por segundo mientras estás en un servidor (los contadores arrancan de cero al entrar): milisegundos desde que abrió, ping, ping de la voz, procesador del programa, de la ventana y de toda la PC, milisegundos que la ventana estuvo ocupada y su pasada más larga, cuadros dibujados, colchón, recortes (total), voz perdida y recibida, espera hacia los parlantes, si transmitís o quién habla, si la voz está lista, y qué despertó a la ventana (avisos propios, mensajes de Windows y el más común); desde la optimización suma cuántas veces se despertaron la ventana, el audio y la red, los bytes por segundo de TCP y UDP en cada sentido, la memoria propia, las fallas de página, cuánto tardó en aparecer la ventana, los píxeles mandados a la pantalla, foco, juego, bloqueada, ahorro de batería y el tamaño del atlas de letras; desde el arreglo de la ventana gris (2026-10-28), los `Reset` de Direct3D que fallaron, el último error de Direct3D (número sin signo: 2289436776 es `D3DERR_DEVICELOST` y 2289436777 `D3DERR_DEVICENOTRESET`) y el último aviso de sesión de Windows de ese segundo (`WTS_*`: 7 bloqueo, 8 desbloqueo). La primera línea dice qué placa de video hay, cómo dibuja (`grafica=`), si los vértices los hace el procesador y la calidad de la voz. Si el archivo no se puede abrir, avisa con un cartel.
- **Programa, archivos de datos** (en `%APPDATA%\Ventrik\Programa`): `programa.dat` (versión 8), `identidad.dat` (y `identidad-vieja-N.dat` si se apartó una), `equipo.dat` y, si se agregaron llaves, `llaves.dat`. Los servidores que crea Hostear van aparte, en `%APPDATA%\Ventrik\Servidores\<nombre>` (con `--carpeta`, en `<carpeta>\Servidores`).
- **Bibliotecas:** versiones, origen y huellas en third_party/VERSIONS.md. Para actualizar una: bajarla, anotarla, reemplazarla y correr `huellas_terceros.ps1 -Actualizar`. Lo nuestro para integrarlas está en `third_party/integracion/`.
- **Fuzzing:** `tools\fuzzing.ps1 [-Segundos N]` (10 minutos si no se dice otra cosa) corre los fuzzers de fuzz/ en 64 y 32 bits, a la vez, con AddressSanitizer. Antes hay que compilarlos con check.ps1, que además los corre 30 segundos cada vez. Se corre largo (10 minutos) solo cuando el paso cambia algo que lee datos de afuera (red, archivos, base del servidor, voz), y mientras pasa otra cosa (GitHub, documentos), nunca durante una prueba a mano en esta PC porque usa todo el procesador; en los demás pasos alcanzan los 30 segundos de check.ps1 (decisión del dueño, 2026-10-24).
  - Son 16 (los de `CMakeLists.txt` y `fuzzing.ps1`), cada uno en 64 y en 32 bits:
    - `fuzz_base`: el archivo `ventrik.db` dañado o armado a mano, con las tablas y las filas cifradas;
    - `fuzz_cadena`: la cadena de cambio de clave del servidor;
    - `fuzz_firma`: los datos y la firma de una llave de seguridad, y el permiso;
    - `fuzz_guardados`: el archivo de servidores guardados, que tiene que volver a armarse byte por byte;
    - `fuzz_hostear`: lo que le pasa el programa al servidor por el caño y `publico.dat`;
    - `fuzz_identidad`: los archivos de la identidad (la clave, la copia, `equipo.dat` y `llaves.dat`) y los de la bóveda y la clave del servidor;
    - `fuzz_nombres`: las reglas de nombres y chat contra otra versión escrita aparte;
    - `fuzz_paquete`: los paquetes de sonidos `.vksonidos`;
    - `fuzz_protocolo`: todos los mensajes;
    - `fuzz_respaldo`: el `.vkservidor` y la base que llega en él;
    - `fuzz_sala`: los mensajes del servidor contra `Sala`, con sus topes;
    - `fuzz_sonido`: los audios de los sonidos propios;
    - `fuzz_textos`: huella, código de dueño, dirección, contraseña y códigos del segundo paso;
    - `fuzz_utf`;
    - `fuzz_voz`: `BufferVoz` y Opus con paquetes al azar;
    - `fuzz_voz_servidor`: datagramas al azar contra `servidor::Voz`, crudos o cifrados por una sesión real.
  - Las compilaciones de fuzzing son los presets `fuzzing64` y `fuzzing32` (v143, nunca se publican). Usan el mismo `_WIN32_WINNT` que la clásica y RtlGenRandom.
  - Lo aprendido queda en `build\fuzzing\corpus`; cada caso que falla, en `build\fuzzing\fallas`. Las semillas de arranque están en `fuzz\semillas`.
  - Código nuevo que lea datos de red o archivos: sumar su fuzzer en fuzz/ y en CMakeLists.txt y fuzzing.ps1.
- **ClamAV y 7-Zip:** `tools\externos.ps1 [-Bajar]` baja (con `-Bajar`) y verifica en `build\externos` los archivos aprobados (huellas fijas y la firma PGP de ClamAV con un anillo de claves propio en `build\externos\gpg`), revisa que lo de la clásica corra en XP (con las listas de `tools\xp.ps1`, las mismas de check.ps1), arma `build\externos\moderna` y `build\externos\clasica` (carpetas `clamav`, `7zip` y `licencias`) y regenera `src\common\antivirus\huellas.cpp` si cambió algo. check.ps1 copia esas carpetas junto a cada compilación y a `build\para_xp`, y pasa igual sin ellas. Nada de esto va a git. Para cambiar de versión: cambiar la tabla del script, borrar `build\externos\abierto` y correrlo con `-Bajar`.
- **Aspecto visual:** docs/aspecto.md (colores, medidas y piezas, y cómo dibujarlas con ImDrawList) y las capturas de docs/pantallas/. Leerlos antes de tocar cualquier pantalla; al terminar una, sacar una captura del mismo tamaño y compararla.
- **Textos:** van en `lang/es.txt` y `lang/en.txt` (`clave = texto`). `tools/generar_textos.cmake` los mete en el `.exe`, y una prueba exige que estén en los dos idiomas.
- **Comparar nombres (`nombre_para_comparar`, src/common/texto.cpp):** plega con `FoldStringW(MAP_FOLDCZONE | MAP_COMPOSITE)` y después `LCMapStringW(LOCALE_INVARIANT, LCMAP_UPPERCASE)`. Antes usaba `MAP_PRECOMPOSED`, pero en XP esa opción, ante una "é" escrita como "e" + acento aparte, **tiraba el acento** (daba "e") en vez de juntarla: "José" y "Jose´" quedaban distintos (se vio con `probar_en_xp.bat`, prueba_texto.cpp:67; en Windows 10 pasaba). `MAP_COMPOSITE` hace lo contrario —separa el acento en las dos formas— y da lo mismo en XP y en Windows 10. `LOCALE_INVARIANT` evita el casing turco/griego. Si `FoldStringW` fallara, `mapear` devuelve vacío y el servidor trata el nombre como "en uso"/rechazado (cierra por las dudas). La clave que el servidor usa para que no se repitan nombres de usuario o de canal **se recalcula siempre desde el nombre en memoria** (`servidor.cpp`, `permisos.cpp`); la columna `canales.comparable` de `ventrik.db` es solo un respaldo del UNIQUE y se reescribe al renombrar, así que el cambio no obliga a migrar la base (los canales con acento creados antes quedan con el valor viejo, que nadie lee). Revisado por subagente y confirmado en la notebook XP el 2026-10-26 (`probar_en_xp.bat` dio SUCCESS).
- **Pendientes:** lo provisorio se marca con `VENTRIK_PENDIENTE("texto sin acentos")` (src/common/pendiente.h). Avisa al compilar sin frenar /WX, y check.ps1 lo lista.
- **Tus preferencias** también están en las memorias:
  - plan antes de cada paso;
  - cada etapa de una (desde el 2026-10-29): todos sus pasos seguidos, con agentes en paralelo, las pruebas automáticas en esta PC y una sola tanda a mano al final, junto con la de XP;
  - medir antes de cambiar;
  - no pedir pruebas largas;
  - comprobar uno mismo todo lo posible;
  - sin comentarios en el código y lo más corto posible, reusando funciones que ya existen.
- **Agentes en paralelo** (desde el 2026-10-29):
  - los worktrees de los agentes salen de `origin/main`, no del `HEAD` local: lo primero que hacen es `git merge --ff-only main`;
  - comparten la carpeta scratchpad: cada uno usa nombres de archivo propios;
  - los pasos que se hacen en paralelo se juntan después con `main` (el 4.9 con el 4.7 y el 4.8, el 4.10 con ambos y el 4.11 con el 4.10). Los números de mensajes se reservan antes para cada agente; igual chocaron el 50, el 30 y el 31 y el 32, y se movieron a 52, 60, 61 y 55 al juntar.

## Decisiones técnicas

Están en docs/decisiones.md (buscar con Grep la que haga falta).

## Trampas de las herramientas

- **PowerShell 5.1:**
  - un `.ps1` con acentos tiene que guardarse en UTF-8 **con BOM**, y check.ps1 tiene fin de línea CRLF: al reemplazar texto adentro, usar `` `r`n ``;
  - `git commit -m` con comillas dobles falla: usar `git commit -F` con un archivo UTF-8 **sin BOM**;
  - si se redirige la salida de error de un programa con `$ErrorActionPreference='Stop'`, PowerShell corta: usar `Continue`.
- **doctest:** `MESSAGE(a + b)` no compila; armar el texto en una variable antes.
- **Dear ImGui:** un texto con final nulo quiere decir "hasta el cero", y un `std::string_view` vacío por defecto tiene el puntero en nulo: ImGui leía memoria que no es suya (se caía con los botones de solo ícono). Las piezas de piezas.cpp pasan siempre `""` cuando el texto está vacío.
- **inet_ntoa e inet_addr** están obsoletas y frenan /WX, y sus reemplazos no existen en XP: Ventrik usa `red::leer_direccion` y `red::a_texto`.
- **Encabezados de terceros:** se incluyen con `<...>` (`/external:anglebrackets /external:W0`); en la clásica hace falta además `/experimental:external`.
- **Mbed TLS 3.6:** `mbedtls/constant_time.h` y `mbedtls/psa_util.h` no avisan que son de C: incluirlos dentro de `extern "C" { }` o no enlaza.
- **SDK 7.1A (el de XP):** su `objbase.h` no compila con `/permissive-`; antes de `windows.h` y `shlobj.h` va `struct IUnknown;` (src/common/archivos.cpp).
- **Nombres de parámetros** como `socket` tapan la función global de Winsock y frenan /W4 (C4459).
- **dumpbin muestra en hexadecimal** la cantidad de manejadores de SafeSEH.
- **Caracteres que dan vuelta el texto** (U+202A–202E, U+2066–2069) dentro del código frenan /WX (C5255, contra "Trojan Source"): en las pruebas van como bytes, por ejemplo `"\xE2\x80\xAE"`.
- **Una prueba no crea su propio `cifrado::Inicio`:** al destruirse apaga PSA y las pruebas que siguen fallan. Ya lo crea tests/main.cpp.
- **El antivirus de Windows** bloquea unos segundos los `.exe` recién hechos: check.ps1 reintenta la copia.
- **libFuzzer** escribe lo que aprende en la **primera** carpeta que recibe: nunca pasarle primero `fuzz\semillas`.
- **AddressSanitizer** guarda la memoria liberada un rato (para detectar usos tardíos), así que el fuzzer llega a unos 600 MB. No es una pérdida: con `ASAN_OPTIONS=quarantine_size_mb=16` se queda en 135 MB.
- **rc.exe** busca los archivos de un `.rc` al lado del `.rc`, no en la carpeta de compilación.
- **Para manejar la ventana desde un programa** (como hará la prueba del 2.6): las teclas van bien como `WM_CHAR`/`WM_KEYDOWN` a la ventana, pero el mouse no: Dear ImGui lee la posición real con `GetCursorPos` cuando el puntero no está sobre la ventana.
- **Start-Process** no pone comillas a los argumentos: con espacios en la ruta del proyecto, ponerlas a mano (fuzzing.ps1 lo hace).
- **VS 2017 (clásica):** una lambda sin captura no ve una `constexpr` local (error C3493): usar `static constexpr`.
- **`/GL` y compilaciones cortadas:** si una compilación se corta o se queda sin memoria (por ejemplo, compilando con los 20 fuzzers corriendo), los archivos del enlace incremental (`*.iobj`, `*.ipdb`) quedan dañados y el enlace falla con errores internos (C1001, LNK1000, LNK2016) en archivos que no cambiaron. Se arregla borrándolos de `build\<versión>`. No compilar mientras corre el fuzzing largo.
- **Corpus que crece:** libFuzzer ejecuta todo el corpus antes de empezar y `-max_total_time` no corta esa parte. El de `fuzz_voz` llegó a 7.646 casos (Opus con AddressSanitizer en 32 bits va a unos 60 a 100 casos por segundo) y solo cargarlo pasaba el límite de check.ps1 ("No terminó a tiempo"). Se compacta con `-merge=1` (quedaron 2.560 con la misma cobertura). `-merge=1` se vuelve a llamar a sí mismo con la ruta sin comillas: con los espacios de la carpeta del proyecto falla, así que se copian el .exe, sus DLL y los corpus a una carpeta sin espacios. Volvió a pasar después de una corrida de 10 minutos (el de 64 bits llegó a 2.953 casos y compactado seguía en 2.875, casi todos con algo propio): desde entonces, en la corrida corta de check.ps1 cada fuzzer carga solo su carpeta y las semillas; en la larga (300 s o más) también la del otro. El 2026-10-26 el de 64 bits llegó a 3.212 casos, a unos 35 por segundo con los 20 fuzzers a la vez: dos corridas de check.ps1 pasaron justo (3.222 casos en total, o sea casi solo la carga) y la tercera no terminó a tiempo. Desde entonces la corrida corta arranca de las semillas en una carpeta vacía (`build\fuzzing\corto`, se borra cada vez) y no toca el corpus guardado; la larga lo sigue cargando entero y es la que lo hace crecer.
- **Compilador:** si aparecen de golpe `C1001` (error interno), `LNK1000` o `LNK2016` con `@comp.id`, se dañaron los archivos incrementales del enlace optimizado (`*.iobj`, `*.ipdb`): se borran junto con el .exe y se vuelve a compilar. Pasó el 2026-10-26 con las pruebas de la moderna; con el disco con lugar de sobra. El 2026-10-27 dio otra señal, sin ningún error al enlazar: ventrik_pruebas.exe se cerraba solo (0xC0000005) en la primera excepción de C++, aun en la prueba de gsl, que no había cambiado. Se arregló igual. Volvió a pasar el 2026-10-29 al juntar el 4.10 con `main` (LNK2016 en `ventrik_pruebas`).
- **PowerShell y funciones de Windows:** `$null` pasado a un parámetro `string` de `Add-Type` llega como `""`, no como nulo (`FindWindowW(clase, $null)` no encuentra nada). Para la ventana del programa, usar `$proceso.MainWindowHandle`.
- **Primer arranque de un .exe recién copiado:** el antivirus de Windows lo revisa y puede tardar más de 300 ms, sobre todo en 32 bits. Las pruebas del antivirus con el clamscan de mentira usan un tope de 10 s (con 300 ms la clásica falló una vez en el primer caso); solo la prueba de "tarda" usa 500 ms a propósito.
- **No correr dos `ventrik_pruebas` a la vez:** `prueba_aviso_windows` usa un activador COM compartido en el registro del usuario y choca con la otra corrida (visto una vez con el agente del 4.10; sola, pasa).

## Pendientes (además de los VENTRIK_PENDIENTE)

- **Tarea fija desde la etapa 5: seguir las versiones de ClamAV, de Netfarm y de 7-Zip.** Al empezar cada etapa (y como mucho cada mes), mirar si salió una versión nueva de la rama de soporte largo de ClamAV (hoy 1.4.6), de la adaptación de Netfarm (hoy 1.5.2 "legacy x86") o de 7-Zip (hoy 26.05). ClamAV puede bloquear una versión 4 meses después de que sale una más nueva de la misma rama (docs/diseno.md, "Windows XP"): antes de ese plazo, nueva versión de Ventrik con las huellas nuevas en `tools\externos.ps1` y las fijas dentro de `ventrik.exe` y `ventrik_servidor.exe`. Si sale un arreglo de seguridad, adelantarlo. La rama 1.4 tiene arreglos hasta el 15 de agosto de 2027: antes de esa fecha, pasar a la siguiente de soporte largo.

- Medición de la limpieza en la HP (registro del dueño, 2026-10-27, unos 11 minutos con voz): el procesador total del programa dio 2 a 3 % hablando, pero la columna `limpieza_us` dio de 40 a 150 ms por segundo, más que todo el proceso. Ese contador mide tiempo de reloj (QueryPerformanceCounter) alrededor de la limpieza, no tiempo de procesador, así que en un solo núcleo puede contar momentos en que corre otro hilo. Revisar cómo se mide antes de sacar conclusiones con él.

- Base de datos del servidor dañada en el disco: hoy el servidor la usa igual y, por ejemplo, un contador de mensajes puede bajar. Decidir (etapa 8) si al abrirla corre `PRAGMA quick_check` y qué hace si falla (avisar, guardar una copia y empezar otra). El 4.9 ya revisa con `integrity_check` la base que se importa, pero no la que está en la carpeta al arrancar. Visto con el fuzzing largo del paso 3.7.

- **De la etapa 4 (2026-10-29):**
  - **Contraseña de arranque con los mismos 32 bytes:** poner o cambiar la contraseña reescribe la bóveda sin cambiar su contenido. Una copia vieja de `boveda.dat` sin contraseña (un respaldo de la carpeta, una copia de sombra de Windows, restos en el disco) todavía abre la clave y el historial en esta cuenta de Windows. Hoy solo hay un aviso en la consola. Lo seguro es una bóveda nueva y volver a sellar la clave y el historial, en un paso aparte. El candado por carpeta que hacía falta para hacerlo con el servidor prendido existe desde el 4.10;
  - **cambiar la contraseña de arranque desde "Configuración del servidor":** hoy solo se hace por consola, con `--contrasena-arranque`. En el asistente, el campo aparece cuando el nivel cifra el historial. Al importar desde Hostear ya se puede poner;
  - **corpus de fuzz_voz:** creció tanto (3.603 casos en 64 bits) que en la corrida larga de 32 bits, con todos a la vez, solo alcanza a repasarlo. `-merge=1` no anduvo en esta carpeta; probar desde una ruta sin espacios o que fuzzing.ps1 no le sume el corpus del otro tamaño a fuzz_voz;
  - **historial con filas inválidas:** las filas que no se pueden leer (o abrir, si están selladas) cuentan en el `LIMIT` de la consulta, así que una página puede traer menos mensajes de los pedidos y `hay_mas` quedar en falso;
  - **código del segundo paso gastado:** un código bueno se gasta aunque después la entrada se rechace por nombre en uso o por base llena;
  - **registro `config_cambiada`:** va sin detalle. Habría que anotar el nivel en un formato que no dependa del idioma del servidor;
  - **línea de uso del servidor:** `servidor_uso` (lang/es.txt), lo primero que imprime ante una opción desconocida, todavía lista solo las opciones viejas. Las nuevas tienen su renglón aparte;
  - **programa.dat versión 8** no tiene semilla en `fuzz/semillas/guardados`. El fuzzer llega igual mutando las de versiones viejas;
  - **medir en la HP:** el banco del costo de cifrar el historial (no hay AES por hardware) y cuánto tarda abrir un respaldo hecho en la PC;
  - **Reforzado y "Configurar":** un servidor nuevo en Reforzado le pide el segundo paso también al dueño. Hasta que lo active, su rol es "ninguno" y "Configurar" desde la tarjeta entra al servidor pero no abre la configuración;
  - **sin arreglar en el 4.10:** en XP, un socket recién creado en otro hilo puede pasar al servidor durante un instante, y el archivo de `--registro` del programa es heredable; otro programa del mismo usuario puede ocupar antes el nombre del evento o del candado y trabar el arranque; los nombres `Local\` no cruzan sesiones de Windows;
  - **llaves de seguridad (4.11):**
    - el bloqueo automático no se puede desbloquear tocando la llave: con llave y sin contraseña maestra, su fila queda apagada. Según el plan del 4.4 tendría que poder usarse con llave;
    - Windows Hello deja la llave guardada si se cancela el alta después de crearla (las llaves USB no guardan nada). La versión de la API que se usa no deja borrarla;
    - el orden en que se prueban las llaves no se recuerda entre aperturas de Ventrik: con la de repuesto, primero aparece el diálogo de la principal;
    - falsa alarma de "posible llave clonada" si se toca la llave en dos conexiones a la vez (muy rara);
    - si se importó la copia mientras la PC estaba bloqueada por la contraseña maestra, la identidad vieja queda en `identidad-vieja-N.dat` (con DPAPI y la maestra) y no se borra, porque no se puede saber si es la misma identidad.
- **Caja del antivirus, endurecer más (5.3, actualizado por el agente H):** la caja ya tiene escritura restringida (`WRITE_RESTRICTED`). Queda como mejora que tampoco pueda LEER casi nada del sistema (token restringido completo, sin `WRITE_RESTRICTED`), que pide darle acceso de lectura a la winstation, el escritorio, `BaseNamedObjects` y las carpetas de ClamAV y de la base (como el sandbox de Chromium). No es un bloqueo.
- **Comprimidos con contraseña, al juntar (5.4):** el 5.2 abre el diálogo cuando el reconocedor del 5.1 (`contrasena_por_cabecera`) dice "sí" o "no se sabe" y la política del servidor pide antivirus; corre `revisar_comprimido` en su hilo de archivos (con el `Antivirus` de la PC, el `Entorno` con `alguien_en_la_voz` y `conseguir_base`), pasa las etapas y el final al diálogo, y sube el comprimido leyendo de `Revisado::trabado` hasta terminar. `fuzz_comprimidos` suma el reconocedor de cabeceras cuando exista. `ui::texto_de_tamano` puede quedar repetido con el del 5.2: dejar uno. La prueba "el servidor, en Máximo, rechaza" es del 5.1 (acá solo se prueba que el diálogo no deja analizar si `servidor_rechaza`). Un comprimido vacío (sin archivos) da "no se pudo", porque 7-Zip no crea la carpeta. En el programa conviene armar el `Antivirus` con `espera_por_memoria` y `espera_por_voz` en 0, así el diálogo dice enseguida "Tu PC no tiene memoria libre suficiente…" o "Salí del canal de voz…" en vez de quedarse hasta una hora en "Analizando…".
- **Servidor en un solo núcleo bajo ataque:** con 10 saludos por segundo y unos 25 ms por firma más el saludo TLS, la HP como servidor igual se puede saturar, y los saludos corren en el mismo hilo que la voz. Lo de fondo llega con un hilo por núcleo (etapa 8) y el modo servidor limitado (etapa 11).
- Las tarjetas guardadas de Inicio todavía muestran la dirección y no el nombre del servidor: guardar el nombre en programa.dat cuando se toquen las tarjetas. Mis servidores (Hostear, paso 4.10) ya muestran el nombre, que sale de `publico.dat`.
- "Tu estado" en Inicio dice "Llega en la etapa 4", pero el estado (Disponible, Ausente) no está en la fila de la etapa 4 del plan, que ya está hecha. Preguntar al dueño en qué etapa va y corregir el cartel.
- De hablar por voz: hasta la etapa 3 no hay limpieza de ruido ni cancelación de eco, así que con parlantes la voz de los demás o el teclado pueden pasar la marca.
- De la optimización: medir en la moderna si conviene pasar a pedazos de audio de 20 ms; cerrar los parlantes después de un rato sin voz (12.2, VENTRIK_PENDIENTE en audio.cpp, falta medir en una PC real); el modo de red liviano de 40 ms (10.4) llega con su ajuste; el gráfico con el ping de la voz (10.6); las reglas del modo Visual (sección 6) se aplican cuando llegue (etapa 10).

- Prueba de 10 minutos (con la primera beta) y prueba larga del puente WinMM en XP.
- Números de la prueba de red entre la PC y la HP 2133, la RAM en la HP 2133, el ancho de banda medido y el arranque.
- Windows 11.
- De las revisiones del 2.1 y 2.2: validar la configuración del servidor cuando se cargue de un archivo (rango del protocolo derecho y sin pasar de `kProtocoloMaximo`; las pruebas usan protocolos 2 a 5).
- Nombres "parecidos" con letras de otro alfabeto: etapa 9.
- Voz, etapa 6: la regla "el UDP viene de la misma IP que el TCP" deja sin voz a casas con dos salidas a internet, algunos CGNAT y servidores con varias placas; revisarla con el relay.
- Voz, etapa 8: un hilo por núcleo en el servidor (en la netbook, un saludo TLS en el mismo hilo puede meter un corte corto en la voz), tope de voces, corrección de errores de Opus cuando hay pérdida.
- Voz: al rotar la clave cada hora, el programa corta la sesión vieja antes de tener la nueva (unos milisegundos de voz perdida que Opus disimula); se puede pasar a "armar la nueva antes de soltar la vieja".
- Microcortes de voz: en la prueba de la parte 3a (PC y HP por WiFi) se oyen cortecitos. En la de la 3b coincidieron con saltos del ping a unos 150 ms y del procesador de la HP (de 22-40 % a 75 %). Medido con `--registro` (ver "Medición del consumo"): son los 10 ms que se tiran hacia los parlantes cuando la espera llega a 120 ms, porque en la HP esa espera crece sola un 0,7 %. En la PC, con la ventana del servidor quieta, 3 cuadros por segundo (el aviso de cada segundo dibuja 3), y con el mouse moviéndose encima, unos 60 (cada movimiento pide 3 cuadros más). El colchón que se ajusta solo llegó con el paso 3.2c; falta medirlo en la HP con `--registro` (columnas `objetivo_ms`, `tardes` y `acelerado_ms`).
- La barra de estado dice "Voz: calidad alta" o "baja" según la PC; "dinámica" llega con la calidad que se ajusta sola en la etapa 8.
- Etapa 12 (futura): compartir pantalla. La preparación está repartida: 2.4 segunda parte (paquete de medios y bit reservado), 2.5 parte 3 (botón con "Pronto"), etapa 4 (paso 6 de Hostear apagado), 8 (subida por prioridades), 9 (permiso apagado) y 10 (proceso de medios). libvpx no entra a third_party/ hasta la 12. Lo primero de esa etapa: cuando el lector acepte el tipo pantalla, separarlo de la voz en el programa (hoy todo medio va a la cola de Opus) y en el servidor (tope propio, y reenviar solo a quien anunció `kFuncionPantalla` y tocó "Mirar"). "La voz sale primero" hoy ya se cumple (el servidor atiende la voz antes que el chat); la cola con prioridades llega en la etapa 8.
- "Varias PCs" (un servidor sostenido entre varias PCs) aparece "en desarrollo" en el paso 6 de Hostear y en Ajustes → Prestar esta PC, pero todavía no está diseñado en docs/diseno.md. Sería la etapa 13, y la etapa 14 usa su algoritmo de reparto.
- Etapa 14 (futura): amigos y llamadas directas. Antes de empezar: elegir una implementación de MLS que compile para XP y preguntar antes de sumarla a third_party/, igual que la DHT y la lista de autoridades de certificados para hablar con Google. Con llaves de seguridad (4.11) la identidad se borra de la PC y queda solo en la copia de recuperación `.vkid`: la copia en Drive no la tiene para llevar. Decidir cómo se recupera todo en ese caso.
- Ajustes, desde que exista (etapa 3): las secciones Prestar esta PC, Amigos y privacidad y Copias de seguridad llevan "PRONTO" en el menú y adentro van desactivadas y marcadas "EN DESARROLLO".
- Nombres en alfabetos que Barlow no tiene (cirílico, griego, hebreo, árabe, chino): se ven como recuadros. Sumar fuentes es decisión del dueño.
- Memoria de la ventana: unos 70 MB en Windows 10 (casi todo de Direct3D 9) y 7 MB en la HP 2133 con XP (medido por el dueño, Administrador de tareas).
- Por VNC, en la HP 2133 la ventana no se ve (en la pantalla de la propia PC sí). El VNC usa un controlador espejo (sin él gasta mucho), y ese controlador no ve lo que dibuja Direct3D. Decisión del dueño: dejarlo así, sin cambios solo para el VNC; la netbook se prueba usándola directamente. Al conectar o cortar el VNC la ventana quedaba gris también en la pantalla de la HP: arreglado el 2026-10-28 (se arma Direct3D de cero, ver "Ventana"); el dueño lo confirmó en la HP: vuelve a dibujar a los 2 segundos.
- Sin Direct3D (XP por Escritorio remoto o en una máquina virtual sin 3D) solo se ve el aviso. Mientras se arrastra el borde de la ventana no se redibuja (la imagen se estira hasta soltar). Con el escritorio de XP en 16 bits el emblema puede quedar invisible (el ícono pierde la transparencia).
- Servidores guardados: no puede haber dos programas abiertos en la misma PC (ver "Un solo Ventrik abierto", después del paso 4.3), así que nadie pisa lo que guardó otro. La tecla para hablar se valida en la lectura y en la escritura (0 es Alt izquierdo; nunca los clics izquierdo y derecho ni Esc).
- `borrar_temporales_de` corre antes de leer: en un disco FAT32, un corte justo entre borrar el archivo viejo y renombrar el nuevo puede perder la lista. Muy poco probable; la función es la misma para todos los archivos.
- `Presentado` va en un solo mensaje: con unas 880 personas no entra en 64 KiB. Partirlo antes de subir `conexiones_maximas` de 512.
- Archivos que este paso no tocó todavía tienen comentarios (bytes.cpp, marcos.h, utf.*, registro.h, inicio.h, proceso.cpp, archivos.cpp): se sacan cuando se toquen.
- Para el paso 2.5 y la reconexión automática (etapa 8): **nunca** reintentar solo después de "la huella no coincide". Es un aviso de seguridad, y 5 intentos en un minuto bloquean 5 minutos la IP de toda la casa.
- Para las etapas 6 y 7: con relay, muchas personas llegan desde la misma IP; los topes por IP y el bloqueo necesitan otra regla ahí. Las pruebas de puerto del directorio no tienen que contar como fallas. Con IPv6, los topes por IP van por bloque /64.
- Ajustar los números de la protección contra inundaciones después de medir en la HP 2133 como servidor (modo servidor limitado).
