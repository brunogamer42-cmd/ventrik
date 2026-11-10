# Ventrik

Programa de voz para grupos, liviano, con servidor propio gratuito.
Documentos (ninguno se carga solo ni se lee entero: buscar con Grep y leer solo la sección que haga falta): estado del trabajo en docs/estado.md (leer primero, actualizar al cerrar cada paso), diseño en docs/diseno.md, plan de etapas en docs/plan.md, detalle de lo ya hecho en docs/historial.md y decisiones técnicas en docs/decisiones.md. Nunca importarlos con @ en este archivo: se cargarían enteros en cada pedido de cada sesión y de cada agente.

## Con quién trabajás
- El dueño del proyecto no programa. Hablale en español, simple y sin jerga.
- Al entregar: decí qué cambió en dos frases y mostrá la salida de tools\check.ps1. Las pruebas a mano van en una sola tanda al final de la etapa, solo con lo que necesita sus manos (la HP con XP, otra PC, el celular), diciendo pantalla, zona y texto exacto de cada botón.
- Si algo contradice docs/diseno.md, pará y preguntá antes de seguir.

## Cómo se trabaja (desde el 2026-10-31)
- Cada etapa se hace de una. Primero el plan: el dueño lo aprueba, con lo que pide permiso arriba de todo (bibliotecas, descargas, cambios a docs/diseno.md). No se arranca hasta que él diga.
- Vos sos el arquitecto y orquestador: planeás, hacés el paso 0 (lo compartido: números de mensajes, formatos, base de datos), repartís los pedidos a agentes y verificás lo que entregan.
- Desde el 2026-11-04 (decisión del dueño) el código de `src/` lo escriben los combos de OmniRoute, también el del paso 0 y el de los arreglos: se escribe el pedido en `pedidos/` y la prueba en `tests/`, se corre `python tools/combo_cycle.py`, se revisa el candidato entero (su diferencia con el original) y entra solo con `python tools/promover.py`. Cómo usarlo: docs/combos.md. Las herramientas MCP de omniroute (`generar_con_triple_verificacion`, `reparar_codigo_roto`) no se usan.
- Cada corrida (desde el 2026-11-09): una sola pasada (generador, auditor, refinador); si no compila o no pasa la prueba, hasta 3 correcciones solo del generador con las líneas del error, y si siguen fallando, una última de Opus (`anthropic/claude-opus-5-5`, con la clave de API del dueño, nunca OAuth). Tope: 150 líneas escritas por pedido. Claude escribe a mano solo si Opus también falla, y lo anota en docs/estado.md.
- Agentes en paralelo sí, pero livianos: cada agente arranca invocando la skill `token-saver:token-saver` (decisión del dueño, 2026-11-04) y cada encargo trae lo justo (las secciones, firmas y reglas que necesita, copiadas o con archivo y línea), nunca "leé el documento entero". Las salidas largas (check.ps1, compilaciones) van a un archivo y se busca en él lo que falla.
- Si la compilación o tools\check.ps1 fallan, o la revisión final encuentra algo, un agente lo convierte en una prueba que falla y en otra corrida de combos (el mejor borrador más una lista corta de correcciones), con el archivo y el error exacto.
- Al terminar la etapa: tools\check.ps1 completo, fuzzing de 10 minutos (nunca durante la prueba del dueño), revisión de toda la etapa con un subagente que no escribió el código, docs al día, build\para_xp listo y build\servidor_de_prueba reiniciado si cambió el protocolo.
- Si algo falla en su prueba: buscar la causa con datos (el registro), sin hacerle repetir pasos, y derivar el arreglo a un agente.

## Compilar y probar
- IMPORTANTE: nada está terminado si tools\check.ps1 no pasa. Compila las dos versiones y corre todas las pruebas.
- Moderna: Windows 10 y 11, x64, Visual Studio 2022 (v143).
- Clásica: Win32, toolset v141_xp, para Windows XP SP3 a 8.1 y Windows 10 de 32 bits. Solo lo de C++17 que soporte el compilador de VS 2017. Se enlaza con /SAFESEH y activa DEP al arrancar con SetProcessDEPPolicy (cargada con GetProcAddress).
- Las dos con la biblioteca de C estática (/MT): un solo .exe, sin instaladores extra.
- Advertencias como errores (/W4 /WX).

## Reglas de código
- Sobre datos de red o archivos, prohibido: memcpy, strcpy, sprintf y new/delete a mano. Usar std::vector, std::string_view, gsl::span y punteros inteligentes.
- Todo mensaje de red pasa por el lector único de src/common/protocol, que valida cada longitud antes de copiar.
- Protocolo: campos de tamaño fijo, little-endian, texto en UTF-8. Nunca mandar structs tal como están en memoria.
- Cifrado: solo Mbed TLS, nunca algoritmos propios. En la versión clásica, los números aleatorios salen de RtlGenRandom.
- En el código común, solo funciones de Windows que existan en XP. Lo de Windows moderno se carga con GetProcAddress y tiene alternativa.
- Bibliotecas: solo las de third_party/, con su versión en third_party/VERSIONS.md. No agregar ninguna sin preguntar.
- Textos visibles: siempre en lang/, nunca escritos en el código.
- Código que lea datos de red o archivos lleva prueba de fuzzing.
- Cambios en cifrado, protocolo o archivos: revisión con un subagente antes de darlos por terminados.
- Sin comentarios en el código. El porqué de una decisión de seguridad o de un arreglo para XP va en docs/estado.md o docs/diseno.md.
- Código lo más corto posible: antes de escribir, buscar si ya hay una función propia, de la biblioteca estándar o de third_party que lo haga.
- Consumo: todo código nuevo cumple los principios de docs/optimizacion.md (sección 2) y las reglas de su etapa (sección 15). Toda pantalla nueva pasa por el banco sin ventana; todo hilo, caché o despertar nuevo se justifica en docs/estado.md.

## Git
- Un commit local por paso, cuando pasa lo automático, con un mensaje en español que diga qué hace. Push a GitHub recién cuando el dueño aprueba la tanda a mano.
- Nunca push --force ni reescribir el historial.
