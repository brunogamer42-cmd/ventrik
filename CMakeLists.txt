cmake_minimum_required(VERSION 3.21)
project(Ventrik LANGUAGES C CXX)

set(VENTRIK_VERSION "" CACHE STRING "Version a compilar: moderna, clasica o fuzzing")

if(NOT MSVC)
  message(FATAL_ERROR "Ventrik se compila con Visual Studio")
endif()
if(VENTRIK_VERSION STREQUAL "moderna")
  if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "La versión moderna es de 64 bits (x64)")
  endif()
  set(VENTRIK_WINDOWS_MINIMO 0x0A00)
elseif(VENTRIK_VERSION STREQUAL "clasica")
  if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4 OR NOT CMAKE_GENERATOR_TOOLSET MATCHES "^v141_xp")
    message(FATAL_ERROR "La versión clásica es de 32 bits (Win32) con el toolset v141_xp")
  endif()
  set(VENTRIK_WINDOWS_MINIMO 0x0501)
  set(CMAKE_VS_GLOBALS "XPDeprecationWarning=false")
elseif(VENTRIK_VERSION STREQUAL "fuzzing")
  if(NOT CMAKE_GENERATOR_TOOLSET MATCHES "^v143")
    message(FATAL_ERROR "El fuzzing usa Visual Studio 2022 (v143), que trae AddressSanitizer")
  endif()
  set(VENTRIK_WINDOWS_MINIMO 0x0501)
  get_filename_component(VENTRIK_CARPETA_COMPILADOR "${CMAKE_CXX_COMPILER}" DIRECTORY)
  if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(VENTRIK_DLL_ASAN "${VENTRIK_CARPETA_COMPILADOR}/clang_rt.asan_dynamic-x86_64.dll")
  else()
    set(VENTRIK_DLL_ASAN "${VENTRIK_CARPETA_COMPILADOR}/clang_rt.asan_dynamic-i386.dll")
  endif()
  if(NOT EXISTS "${VENTRIK_DLL_ASAN}")
    message(FATAL_ERROR "Falta AddressSanitizer de Visual Studio (${VENTRIK_DLL_ASAN})")
  endif()
elseif(VENTRIK_VERSION STREQUAL "asan")
  if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR NOT CMAKE_GENERATOR_TOOLSET MATCHES "^v143")
    message(FATAL_ERROR "La versión asan es de 64 bits (x64) con Visual Studio 2022 (v143)")
  endif()
  set(VENTRIK_WINDOWS_MINIMO 0x0A00)
  get_filename_component(VENTRIK_CARPETA_COMPILADOR "${CMAKE_CXX_COMPILER}" DIRECTORY)
  set(VENTRIK_DLL_ASAN "${VENTRIK_CARPETA_COMPILADOR}/clang_rt.asan_dynamic-x86_64.dll")
  if(NOT EXISTS "${VENTRIK_DLL_ASAN}")
    message(FATAL_ERROR "Falta AddressSanitizer de Visual Studio (${VENTRIK_DLL_ASAN})")
  endif()
else()
  message(FATAL_ERROR "Elegí la versión con: cmake --preset moderna, clasica, fuzzing64, fuzzing32 o asan64")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_library(ventrik_opciones_base INTERFACE)
target_compile_definitions(ventrik_opciones_base INTERFACE
  _WIN32_WINNT=${VENTRIK_WINDOWS_MINIMO} WINVER=${VENTRIK_WINDOWS_MINIMO})
target_compile_options(ventrik_opciones_base INTERFACE
  /GS)
target_link_options(ventrik_opciones_base INTERFACE
  /WX /DYNAMICBASE /NXCOMPAT)
if(NOT VENTRIK_VERSION STREQUAL "fuzzing" AND NOT VENTRIK_VERSION STREQUAL "asan")
  target_compile_options(ventrik_opciones_base INTERFACE /guard:cf)
  target_link_options(ventrik_opciones_base INTERFACE /guard:cf)
  if(NOT VENTRIK_PRUEBAS_RAPIDAS)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
  endif()
endif()
if(VENTRIK_VERSION STREQUAL "clasica")
  target_compile_definitions(ventrik_opciones_base INTERFACE VENTRIK_CLASICA=1)
  target_link_options(ventrik_opciones_base INTERFACE /SAFESEH /DEPENDENTLOADFLAG:0x800)
elseif(VENTRIK_VERSION STREQUAL "fuzzing")
  target_compile_definitions(ventrik_opciones_base INTERFACE VENTRIK_FUZZING=1)
  target_compile_options(ventrik_opciones_base INTERFACE /fsanitize=address /fsanitize=fuzzer /Zi)
  target_link_options(ventrik_opciones_base INTERFACE /DEBUG /INCREMENTAL:NO)
elseif(VENTRIK_VERSION STREQUAL "asan")
  target_compile_definitions(ventrik_opciones_base INTERFACE VENTRIK_MODERNA=1)
  target_compile_options(ventrik_opciones_base INTERFACE /fsanitize=address /Zi)
  target_link_options(ventrik_opciones_base INTERFACE /DEBUG /INCREMENTAL:NO)
else()
  target_compile_definitions(ventrik_opciones_base INTERFACE VENTRIK_MODERNA=1)
  target_link_options(ventrik_opciones_base INTERFACE /HIGHENTROPYVA /DEPENDENTLOADFLAG:0x800)
endif()

add_library(ventrik_opciones INTERFACE)
target_link_libraries(ventrik_opciones INTERFACE ventrik_opciones_base)
target_compile_options(ventrik_opciones INTERFACE
  /W4 /WX
  /utf-8
  /permissive-
  /Zc:__cplusplus
  /external:anglebrackets /external:W0)
if(VENTRIK_VERSION STREQUAL "clasica")
  target_compile_options(ventrik_opciones BEFORE INTERFACE /experimental:external)
endif()
target_compile_definitions(ventrik_opciones INTERFACE
  UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)

if(VENTRIK_VERSION STREQUAL "fuzzing" OR VENTRIK_VERSION STREQUAL "asan")
  add_subdirectory(third_party EXCLUDE_FROM_ALL)
else()
  add_subdirectory(third_party)
endif()

add_library(ventrik_sistema STATIC src/common/sistema.cpp)
target_include_directories(ventrik_sistema PUBLIC src)
target_link_libraries(ventrik_sistema PRIVATE ventrik_opciones)

if(VENTRIK_VERSION STREQUAL "clasica" OR VENTRIK_VERSION STREQUAL "fuzzing")
  add_library(ventrik_entropia_xp STATIC src/common/entropia_xp.cpp)
  target_include_directories(ventrik_entropia_xp PRIVATE src)
  target_link_libraries(ventrik_entropia_xp PRIVATE ventrik_opciones ventrik_sistema mbedtls gsl)
endif()

file(GLOB VENTRIK_ARCHIVOS_LANG CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/lang/*.txt")
set(VENTRIK_GENERADO "${PROJECT_BINARY_DIR}/generado")
add_custom_command(
  OUTPUT "${VENTRIK_GENERADO}/textos_generados.h"
  COMMAND "${CMAKE_COMMAND}"
          "-DCARPETA_LANG=${PROJECT_SOURCE_DIR}/lang"
          "-DSALIDA=${VENTRIK_GENERADO}/textos_generados.h"
          -P "${PROJECT_SOURCE_DIR}/tools/generar_textos.cmake"
  DEPENDS ${VENTRIK_ARCHIVOS_LANG} "${PROJECT_SOURCE_DIR}/tools/generar_textos.cmake"
  COMMENT "Generando los textos desde lang/"
  VERBATIM)

add_library(ventrik_comun STATIC
  src/common/archivos.cpp
  src/common/carpeta_de_archivos.cpp
  src/common/niveles.cpp
  src/common/nombre_de_fabrica.cpp
  src/common/plegado.cpp
  src/client/horas.cpp
  src/common/cifrado/base32.cpp
  src/common/cifrado/boveda.cpp
  src/common/cifrado/cadena.cpp
  src/common/cifrado/clave.cpp
  src/common/cifrado/codigo_dueno.cpp
  src/common/cifrado/dpapi.cpp
  src/common/cifrado/huella.cpp
  src/common/cifrado/identidad.cpp
  src/common/cifrado/inicio.cpp
  src/common/cifrado/llave.cpp
  src/common/cifrado/sobre.cpp
  src/common/cifrado/tls.cpp
  src/common/cifrado/totp.cpp
  src/common/proceso.cpp
  src/common/protocol/bytes.cpp
  src/common/protocol/caminos.cpp
  src/common/protocol/directorio_ficha.cpp
  src/common/protocol/ping_publico.cpp
  src/common/protocol/directorio_config.cpp
  src/common/protocol/lista_del_servidor.cpp
  src/common/protocol/directorio_fichas.cpp
  src/common/protocol/ficha_firmada.cpp
  src/common/protocol/libreta_nodos.cpp
  src/common/protocol/libreta_nodos_fallos.cpp
  src/common/protocol/libreta_nodos_bytes.cpp
  src/common/protocol/nodo_mensajes.cpp
  src/common/protocol/nodo_mensajes_fichas.cpp
  src/common/protocol/lista_de_nodo_destino.cpp
  src/common/protocol/lista_de_nodo_topes.cpp
  src/common/protocol/lista_de_nodo.cpp
  src/common/protocol/lista_de_nodo_comprobar.cpp
  src/common/protocol/lista_de_nodo_cajones.cpp
  src/common/protocol/intercambio_nodo_lados.cpp
  src/common/protocol/intercambio_nodo_recibir.cpp
  src/common/protocol/intercambio_nodo.cpp
  src/common/protocol/directorio_reportes.cpp
  src/common/protocol/directorio_mensajes.cpp
  src/common/protocol/directorio_lista.cpp
  src/common/protocol/directorio_partes.cpp
  src/common/protocol/huella_lenta.cpp
  src/common/protocol/enlaces.cpp
  src/common/protocol/marcos.cpp
  src/common/protocol/mensajes.cpp
  src/common/protocol/hostear.cpp
  src/common/protocol/negociacion.cpp
  src/common/protocol/pedidos.cpp
  src/common/protocol/pedidos_de_red.cpp
  src/common/protocol/relay.cpp
  src/relay/consulta.cpp
  src/common/protocol/relay_mensajes.cpp
  src/common/protocol/transferencias.cpp
  src/common/antivirus/base.cpp
  src/common/antivirus/caja.cpp
  src/common/antivirus/carpetas.cpp
  src/common/antivirus/clamav.cpp
  src/common/antivirus/de_fabrica.cpp
  src/common/antivirus/huellas.cpp
  src/common/antivirus/lectores.cpp
  src/common/red/placas.cpp
  src/common/red/red.cpp
  src/common/sin_administrador.cpp
  src/common/texto.cpp
  src/common/textos.cpp
  src/common/tipos_de_archivo.cpp
  src/common/utf.cpp
  src/common/velocidad.cpp
  src/server/firewall.cpp
  "${VENTRIK_GENERADO}/textos_generados.h")
target_include_directories(ventrik_comun PUBLIC src "${VENTRIK_GENERADO}")
target_link_libraries(ventrik_comun PUBLIC ventrik_opciones ventrik_sistema gsl mbedtls argon2 miniz ws2_32 shell32 crypt32 advapi32 iphlpapi ole32 oleaut32)

if(VENTRIK_VERSION STREQUAL "fuzzing")
  foreach(fuzzer fuzz_archivos fuzz_base fuzz_buzon fuzz_cadena fuzz_caminos fuzz_clamav fuzz_comprimidos fuzz_copias fuzz_direcciones fuzz_directorio fuzz_enlaces fuzz_firma fuzz_guardados fuzz_hostear fuzz_identidad fuzz_lista_del_directorio fuzz_lista_servidor
          fuzz_motor fuzz_nodo fuzz_nombres fuzz_paquete fuzz_ping_publico fuzz_protocolo fuzz_red_local fuzz_reportes_programa fuzz_relay fuzz_respaldo fuzz_sala fuzz_sonido fuzz_textos fuzz_tipos fuzz_upnp fuzz_utf fuzz_vuelta_directorio
          fuzz_voz fuzz_voz_servidor)
    add_executable(${fuzzer} fuzz/${fuzzer}.cpp)
    target_link_libraries(${fuzzer} PRIVATE ventrik_comun)
    add_custom_command(TARGET ${fuzzer} POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${VENTRIK_DLL_ASAN}" "$<TARGET_FILE_DIR:${fuzzer}>"
      VERBATIM)
  endforeach()
  target_sources(fuzz_base PRIVATE src/server/almacen.cpp src/server/base.cpp src/server/base_lista.cpp src/server/base_red.cpp src/server/base_upnp.cpp
                 src/server/base_invitaciones.cpp src/server/base_invitaciones_uso.cpp)
  target_sources(fuzz_archivos PRIVATE src/server/almacen.cpp src/server/base.cpp src/server/permisos.cpp src/server/puesto_base.cpp
                 src/server/puesto_subidas.cpp src/server/puesto_bajadas.cpp src/server/puesto_cuarentena.cpp
                 src/server/proteccion.cpp)
  target_link_libraries(fuzz_archivos PRIVATE sqlite)
  target_sources(fuzz_guardados PRIVATE src/client/guardados.cpp src/client/silencios.cpp)
  target_sources(fuzz_copias PRIVATE src/client/lista_guardada.cpp src/client/reportes_guardados.cpp)
  target_sources(fuzz_identidad PRIVATE src/client/mi_identidad.cpp)
  target_sources(fuzz_enlaces PRIVATE src/client/invitacion.cpp)
  target_sources(fuzz_comprimidos PRIVATE src/client/lista_de_7zip.cpp)
  target_sources(fuzz_motor PRIVATE src/client/motor_de_archivos.cpp src/client/descargas.cpp src/client/comprimidos.cpp
                 src/client/lista_de_7zip.cpp)
  target_link_libraries(fuzz_motor PRIVATE ole32)
  target_sources(fuzz_sala PRIVATE src/client/avisos.cpp src/client/guardados.cpp src/client/horas.cpp src/client/sala.cpp
                                   src/client/silencios.cpp)
  target_sources(fuzz_textos PRIVATE src/client/avisos.cpp src/client/horas.cpp src/client/silencios.cpp
                                     src/server/contrasena.cpp)
  target_sources(fuzz_respaldo PRIVATE src/server/almacen.cpp src/server/base.cpp src/server/contrasena.cpp src/server/mudanza.cpp src/server/respaldo.cpp)
  target_link_libraries(fuzz_base PRIVATE sqlite)
  target_link_libraries(fuzz_respaldo PRIVATE sqlite)
  target_sources(fuzz_voz_servidor PRIVATE src/server/proteccion.cpp src/server/voz.cpp src/server/voz_numeros.cpp)
  target_sources(fuzz_upnp PRIVATE src/server/upnp.cpp)
  target_sources(fuzz_lista_del_directorio PRIVATE src/client/lista_del_directorio_respuesta.cpp)
  target_sources(fuzz_lista_servidor PRIVATE src/server/lista_publica.cpp src/server/lista_tiempos.cpp src/server/respuesta_al_directorio.cpp src/server/prueba_en_segundo_plano.cpp src/server/consulta_al_directorio_leer.cpp src/server/consulta_al_directorio_responder.cpp
                 src/server/consulta_al_directorio.cpp src/server/anotaciones_reglas.cpp src/server/anotaciones.cpp src/server/anotaciones_vuelta.cpp src/server/puente_eleccion.cpp src/server/puente_anotar.cpp src/server/proteccion.cpp)
  target_sources(fuzz_red_local PRIVATE src/server/proteccion.cpp src/client/red_local.cpp src/client/guardados.cpp
                 src/client/silencios.cpp)
  target_sources(fuzz_relay PRIVATE src/relay/opciones.cpp src/relay/filtros.cpp src/relay/enchufes.cpp src/relay/registro_relay.cpp
                 src/relay/anotar.cpp src/relay/servidores.cpp src/relay/servidores_lista.cpp src/relay/codigos.cpp
                 src/relay/voz.cpp src/relay/voz_caminos.cpp src/relay/puentes.cpp src/relay/puentes_admitir.cpp src/relay/bombeo.cpp
                 src/relay/prueba.cpp src/relay/prueba_avanzar.cpp src/relay/consultas.cpp src/relay/consultas_programa.cpp
                 src/relay/consultas_servidor.cpp src/relay/consultas_anotar.cpp src/relay/consultas_aviso.cpp
                 src/server/proteccion.cpp src/server/registro.cpp)
  target_compile_definitions(fuzz_relay PRIVATE FD_SETSIZE=2048)
  target_sources(fuzz_vuelta_directorio PRIVATE src/directory/base_directorio.cpp src/directory/base_directorio_guardar.cpp
                 src/directory/base_directorio_nombres.cpp src/directory/topes_fichas.cpp src/directory/topes_lista.cpp
                 src/directory/libro.cpp src/directory/libro_caminos.cpp src/directory/libro_anotar.cpp
                 src/directory/libro_comprobar.cpp src/directory/libro_vencer.cpp src/directory/libro_foto.cpp
                 src/directory/registro_directorio.cpp src/directory/consultas_directorio.cpp src/directory/anotar_ficha.cpp
                 src/directory/mandar_lista.cpp src/directory/consultas_prueba.cpp
                 src/relay/opciones.cpp src/relay/filtros.cpp src/relay/enchufes.cpp src/relay/registro_relay.cpp
                 src/relay/prueba.cpp src/relay/prueba_avanzar.cpp src/server/proteccion.cpp src/server/registro.cpp src/directory/buzon.cpp src/directory/buzon_topes.cpp src/directory/base_directorio_reportes.cpp src/directory/base_directorio_reportes_leer.cpp
                 src/directory/consola_ordenes.cpp src/directory/consola_ver.cpp
                 src/directory/consola_hilo.cpp)
  target_compile_definitions(fuzz_vuelta_directorio PRIVATE FD_SETSIZE=2048)
  target_link_libraries(fuzz_vuelta_directorio PRIVATE sqlite)
  target_sources(fuzz_buzon PRIVATE src/directory/base_directorio.cpp src/directory/base_directorio_guardar.cpp
                 src/directory/base_directorio_nombres.cpp src/directory/topes_fichas.cpp src/directory/topes_lista.cpp
                 src/directory/libro.cpp src/directory/libro_caminos.cpp src/directory/libro_anotar.cpp
                 src/directory/libro_comprobar.cpp src/directory/libro_vencer.cpp src/directory/libro_foto.cpp
                 src/directory/registro_directorio.cpp src/directory/consultas_directorio.cpp src/directory/anotar_ficha.cpp
                 src/directory/mandar_lista.cpp src/directory/consultas_prueba.cpp
                 src/relay/opciones.cpp src/relay/filtros.cpp src/relay/enchufes.cpp src/relay/registro_relay.cpp
                 src/relay/prueba.cpp src/relay/prueba_avanzar.cpp src/server/proteccion.cpp src/server/registro.cpp
                 src/directory/buzon.cpp src/directory/buzon_topes.cpp src/directory/base_directorio_reportes.cpp
                 src/directory/base_directorio_reportes_leer.cpp src/directory/consola_ordenes.cpp src/directory/consola_ver.cpp
                 src/directory/consola_hilo.cpp)
  target_compile_definitions(fuzz_buzon PRIVATE FD_SETSIZE=2048)
  target_link_libraries(fuzz_buzon PRIVATE sqlite)
  target_sources(fuzz_reportes_programa PRIVATE src/client/registro_del_programa.cpp src/client/limpiar_registro.cpp
                 src/client/limpiar_registro_privadas.cpp src/client/reportes_armar.cpp src/client/reportes_previa.cpp
                 src/client/reportes_datos.cpp src/client/reportes_plan.cpp src/client/envio_de_reportes_vuelta.cpp
                 src/client/reportes_guardados.cpp src/client/horas.cpp src/client/guardados.cpp src/client/cierre.cpp
                 src/client/cierre_marca.cpp src/client/registro_del_programa_linea.cpp src/client/limpiar_registro_ipv6.cpp
                 src/client/limpiar_registro_red.cpp src/client/reportes_texto.cpp src/client/silencios.cpp)
  target_link_libraries(fuzz_upnp PRIVATE miniupnpc)
  target_sources(fuzz_voz PRIVATE src/client/buffer_voz.cpp src/client/canal_voz.cpp src/client/limpieza.cpp
                 src/client/motor_voz.cpp src/client/voz_primero.cpp)
  target_link_libraries(fuzz_voz PRIVATE opus rnnoise speexdsp)
  foreach(fuzzer fuzz_paquete fuzz_sonido)
    target_sources(${fuzzer} PRIVATE src/client/audio.cpp src/client/buffer_voz.cpp src/client/limpieza.cpp
                   src/client/motor_voz.cpp src/client/paquete_de_sonidos.cpp src/client/sonidos.cpp
                   src/client/voz_primero.cpp)
    target_link_libraries(${fuzzer} PRIVATE opus rnnoise speexdsp miniaudio miniz jsmn winmm ole32)
  endforeach()
  return()
endif()

add_library(ventrik_proteccion STATIC src/server/proteccion.cpp src/server/registro.cpp)
target_link_libraries(ventrik_proteccion PUBLIC ventrik_comun)

add_library(ventrik_servidor_base STATIC
  src/server/almacen.cpp src/server/base.cpp src/server/base_lista.cpp src/server/base_red.cpp src/server/base_upnp.cpp src/server/base_invitaciones.cpp src/server/base_invitaciones_uso.cpp src/server/comprobador.cpp src/server/contrasena.cpp src/server/crear.cpp src/server/invitaciones.cpp src/server/permisos.cpp
  src/server/mudanza.cpp src/server/respaldo.cpp
  src/server/servidor.cpp src/server/servidor_red.cpp src/server/voz.cpp src/server/voz_numeros.cpp src/server/archivos.cpp src/server/puesto_base.cpp
  src/server/puesto_subidas.cpp src/server/puesto_bajadas.cpp src/server/puesto_cuarentena.cpp src/server/upnp.cpp src/server/prueba_de_puerto.cpp src/server/puente_anotar.cpp src/server/puente_eleccion.cpp src/server/puente_consulta.cpp src/server/puente_consulta_leer.cpp src/server/puente_datos.cpp src/server/puente_relay_personas.cpp src/server/puente_relay.cpp src/server/puente_relay_avisos.cpp src/server/servidor_relay.cpp src/server/lista_publica.cpp src/server/lista_tiempos.cpp src/server/respuesta_al_directorio.cpp src/server/prueba_en_segundo_plano.cpp src/server/consulta_al_directorio_leer.cpp src/server/consulta_al_directorio_responder.cpp src/server/consulta_al_directorio.cpp src/server/anotaciones_reglas.cpp src/server/anotaciones.cpp src/server/anotaciones_vuelta.cpp src/server/servidor_lista.cpp src/server/nodo_atender_armar.cpp src/server/nodo_atender.cpp src/server/nodo_salida_partes.cpp src/server/nodo_salida.cpp)
target_link_libraries(ventrik_servidor_base PUBLIC ventrik_proteccion ventrik_comun sqlite miniupnpc ole32 oleaut32)
target_compile_definitions(ventrik_servidor_base PRIVATE FD_SETSIZE=1024)

if(VENTRIK_VERSION STREQUAL "asan")
  add_executable(ventrik_servidor src/server/main.cpp)
  target_link_libraries(ventrik_servidor PRIVATE ventrik_servidor_base)
  add_custom_command(TARGET ventrik_servidor POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${VENTRIK_DLL_ASAN}" "$<TARGET_FILE_DIR:ventrik_servidor>"
    VERBATIM)
  return()
endif()

add_library(ventrik_carga_diferida INTERFACE)
target_link_libraries(ventrik_carga_diferida INTERFACE delayimp)
foreach(dll bcrypt crypt32 d3d9 imm32 iphlpapi psapi winmm ws2_32)
  target_link_options(ventrik_carga_diferida INTERFACE /DELAYLOAD:${dll}.dll)
endforeach()
target_link_options(ventrik_carga_diferida INTERFACE /IGNORE:4199)

add_library(ventrik_cliente_base STATIC
  src/client/arranque.cpp src/client/audio.cpp src/client/avisos.cpp src/client/buffer_voz.cpp src/client/canal_voz.cpp
  src/client/conexion.cpp src/client/conexion_relay.cpp src/client/relay_elegido.cpp src/client/codigo_por_relay.cpp src/client/cuando_suena.cpp src/client/invitacion.cpp src/client/prueba_de_audio.cpp
  src/client/diagnostico.cpp src/client/guardados.cpp src/client/limpieza.cpp src/client/mi_identidad.cpp
  src/client/mis_servidores.cpp
  src/client/motor_voz.cpp src/client/paquete_de_sonidos.cpp src/client/sala.cpp src/client/salida_de_windows.cpp
  src/client/sesion.cpp src/client/silencios.cpp src/client/sonidos.cpp src/client/vigia.cpp src/client/webauthn.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/voz_primero.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/comprimidos.cpp src/client/lista_de_7zip.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/descargas.cpp src/client/motor_de_archivos.cpp
               src/client/hilo_de_archivos.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/bajados.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/lista_guardada.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/reportes_guardados.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/lista_del_directorio_respuesta.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/lista_del_directorio.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/ping_de_explorar.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/ping_por_relay.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/busqueda_publica.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/busqueda_publica_guardados.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/explorar_publicos.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/explorar_publicos_hilo.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/explorar_publicos_vuelta.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/red_local.cpp src/client/busqueda_red_local.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/registro_del_programa_linea.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/registro_del_programa.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/cierre_marca.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/cierre.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/limpiar_registro_red.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/limpiar_registro_ipv6.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/limpiar_registro.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/limpiar_registro_privadas.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/reportes_texto.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/reportes_armar.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/reportes_previa.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/reportes_plan.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/reportes_datos.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/envio_de_reportes_vuelta.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/envio_de_reportes.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/buzon_en_curso.cpp)
target_link_libraries(ventrik_cliente_base PUBLIC ventrik_comun psapi opus miniaudio winmm rnnoise speexdsp ole32 miniz jsmn
                      comdlg32)
add_library(ventrik_interfaz STATIC
  src/client/ui/aviso_ventana.cpp src/client/ui/aviso_windows.cpp src/client/ui/dibujante.cpp src/client/ui/explorar.cpp src/client/ui/iconos.cpp src/client/ui/inicio.cpp src/client/ui/invitar.cpp
  src/client/ui/reportar_atender.cpp
  src/client/ui/reportar_control.cpp
  src/client/ui/reportar_enviar.cpp
  src/client/ui/reportar_mios.cpp
  src/client/ui/reportar.cpp
  src/client/ui/ajustes_directorios.cpp
  src/client/ui/ajustes_directorios_agregar.cpp
  src/client/ui/explorar_publicos.cpp
  src/client/ui/explorar_publicos_barra.cpp
  src/client/ui/explorar_guardados.cpp
  src/client/ui/explorar_detalle.cpp
  src/client/ui/explorar_filas.cpp
  src/client/ui/explorar_estado.cpp
  src/client/ui/ajustes.cpp src/client/ui/hostear.cpp src/client/ui/menu_avisos.cpp src/client/ui/piezas.cpp
  src/client/ui/programa.cpp src/client/ui/qr.cpp src/client/ui/servidor.cpp src/client/ui/ventana.cpp)
target_link_libraries(ventrik_interfaz PUBLIC ventrik_cliente_base imgui qrcodegen d3d9 user32 gdi32)
target_sources(ventrik_interfaz PRIVATE src/client/ui/protegido.cpp)

add_executable(ventrik WIN32 src/client/main.cpp src/client/ventrik.rc)
target_link_libraries(ventrik PRIVATE ventrik_interfaz ventrik_carga_diferida)

add_executable(ventrik_servidor src/server/main.cpp)
target_link_libraries(ventrik_servidor PRIVATE ventrik_servidor_base ventrik_carga_diferida)

add_library(ventrik_relay_comun STATIC
  src/relay/opciones.cpp src/relay/filtros.cpp src/relay/enchufes.cpp src/relay/registro_relay.cpp src/relay/prueba.cpp src/relay/prueba_avanzar.cpp src/relay/consola.cpp)
target_compile_definitions(ventrik_relay_comun PUBLIC FD_SETSIZE=2048)
target_link_libraries(ventrik_relay_comun PUBLIC ventrik_proteccion)

add_library(ventrik_relay_base STATIC
  src/relay/anotar.cpp src/relay/servidores.cpp src/relay/codigos.cpp src/relay/voz.cpp src/relay/voz_caminos.cpp src/relay/puentes.cpp src/relay/bombeo.cpp src/relay/consultas.cpp src/relay/consultas_programa.cpp src/relay/consultas_servidor.cpp src/relay/consultas_anotar.cpp src/relay/relay.cpp src/relay/relay_aceptar.cpp src/relay/relay_puentes.cpp src/relay/servidores_lista.cpp src/relay/relay_armar.cpp src/relay/relay_vencer.cpp src/relay/puentes_admitir.cpp src/relay/consultas_aviso.cpp src/relay/arranque.cpp)
target_compile_definitions(ventrik_relay_base PUBLIC FD_SETSIZE=2048)
target_link_libraries(ventrik_relay_base PUBLIC ventrik_relay_comun)

add_executable(ventrik_relay src/relay/main.cpp)
target_link_libraries(ventrik_relay PRIVATE ventrik_relay_base ventrik_carga_diferida)

add_library(ventrik_directorio_base STATIC src/directory/base_directorio.cpp src/directory/opciones_directorio.cpp src/directory/topes_fichas.cpp src/directory/topes_lista.cpp src/directory/base_directorio_guardar.cpp src/directory/base_directorio_nombres.cpp src/directory/libro_caminos.cpp src/directory/libro.cpp src/directory/libro_anotar.cpp src/directory/libro_comprobar.cpp src/directory/libro_vencer.cpp src/directory/libro_foto.cpp src/directory/resolutor.cpp src/directory/comprobaciones.cpp src/directory/comprobaciones_avanzar.cpp src/directory/registro_directorio.cpp src/directory/anotar_ficha.cpp src/directory/mandar_lista.cpp src/directory/consultas_prueba.cpp src/directory/consultas_directorio.cpp src/directory/directorio.cpp src/directory/directorio_aceptar.cpp src/directory/directorio_vuelta.cpp src/directory/directorio_comprobar.cpp src/directory/directorio_tareas.cpp src/directory/directorio_correr.cpp src/directory/arranque_directorio.cpp src/directory/base_directorio_reportes.cpp src/directory/base_directorio_reportes_leer.cpp src/directory/buzon_topes.cpp src/directory/buzon.cpp src/directory/consola_ver.cpp src/directory/consola_hilo.cpp src/directory/consola_ordenes.cpp)
target_link_libraries(ventrik_directorio_base PUBLIC ventrik_relay_comun sqlite)
add_executable(ventrik_directorio src/directory/main.cpp)
target_link_libraries(ventrik_directorio PRIVATE ventrik_directorio_base ventrik_carga_diferida)

add_executable(ventrik_sonidos tools/sonidos.cpp)
target_link_libraries(ventrik_sonidos PRIVATE ventrik_cliente_base)

add_executable(clamav_falso tests/clamav_falso.cpp)
target_link_libraries(clamav_falso PRIVATE ventrik_opciones shell32 user32 crypt32)

enable_testing()
add_executable(ventrik_pruebas
  tests/main.cpp
  tests/programa_de_pruebas.cpp
  tests/diagnostico_caja_xp.cpp
  tests/prueba_antivirus.cpp
  tests/prueba_caja_con_internet.cpp
  tests/prueba_escritorio_de_la_caja.cpp
  tests/prueba_argon2.cpp
  tests/prueba_aviso_windows.cpp
  tests/prueba_avisos.cpp
  tests/prueba_base.cpp
  tests/prueba_cab_base_directorio.cpp
  tests/prueba_base_directorio.cpp
  tests/prueba_directorio_reporte_punta_a_punta.cpp
  tests/prueba_directorio_consultas_reportes.cpp
  tests/prueba_directorio_consola_ordenes.cpp
  tests/prueba_directorio_consola_hilo.cpp
  tests/prueba_directorio_consola_ver.cpp
  tests/prueba_directorio_buzon_mandar.cpp
  tests/prueba_directorio_buzon_topes.cpp
  tests/prueba_directorio_reportes_leer.cpp
  tests/prueba_directorio_reportes_guardar.cpp
  tests/prueba_cab_buzon.cpp
  tests/prueba_directorio_secure_delete.cpp
  tests/prueba_directorio_reportes_tipos.cpp
  tests/prueba_directorio_opciones_buzon.cpp
  tests/prueba_buzon_marco_grande.cpp
  tests/prueba_nombre_de_reporte.cpp
  tests/prueba_base_lista.cpp
  tests/prueba_cab_directorio_ficha.cpp
  tests/prueba_cab_ping_publico.cpp
  tests/prueba_cab_directorio_config.cpp
  tests/prueba_cab_lista_del_servidor.cpp
  tests/prueba_cab_lista_publica.cpp
  tests/prueba_cab_anotaciones_consulta.cpp
  tests/prueba_cab_anotaciones.cpp
  tests/prueba_cab_directorio_fichas.cpp
  tests/prueba_cab_ficha_firmada.cpp
  tests/prueba_cab_libreta_nodos.cpp
  tests/prueba_cab_directorio_mensajes.cpp
  tests/prueba_cab_directorio_lista.cpp
  tests/prueba_cab_directorio_reportes.cpp
  tests/prueba_cab_envio_de_reportes.cpp
  tests/prueba_cab_lista_guardada.cpp
  tests/prueba_cab_explorar.cpp
  tests/prueba_cab_explorar_publicos.cpp
  tests/prueba_cab_busqueda_publica.cpp
  tests/prueba_cab_ping_de_explorar.cpp
  tests/prueba_cab_lista_del_directorio.cpp
  tests/prueba_cab_hola_envuelto.cpp
  tests/prueba_cab_reportes_guardados.cpp
  tests/prueba_cab_reportar.cpp
  tests/prueba_cab_reportes.cpp
  tests/prueba_cab_cierre.cpp
  tests/prueba_cierre_marca.cpp
  tests/prueba_cierre.cpp
  tests/prueba_cab_registro_del_programa.cpp
  tests/prueba_directorio_ficha.cpp
  tests/prueba_ping_publico.cpp
  tests/prueba_enlace_directorio.cpp
  tests/prueba_directorio_config.cpp
  tests/prueba_lista_del_servidor_tipos.cpp
  tests/prueba_lista_del_servidor.cpp
  tests/prueba_directorio_fichas.cpp
  tests/prueba_ficha_firmada.cpp
  tests/prueba_libreta_nodos.cpp
  tests/prueba_libreta_nodos_fallos.cpp
  tests/prueba_libreta_nodos_bytes.cpp
  tests/prueba_soy_nodo.cpp
  tests/prueba_cab_nodo_mensajes.cpp
  tests/prueba_nodo_mensajes.cpp
  tests/prueba_nodo_mensajes_fichas.cpp
  tests/prueba_cab_lista_de_nodo.cpp
  tests/prueba_lista_de_nodo_destino.cpp
  tests/prueba_lista_de_nodo_topes.cpp
  tests/prueba_lista_de_nodo.cpp
  tests/prueba_lista_de_nodo_comprobar.cpp
  tests/prueba_lista_de_nodo_cajones.cpp
  tests/prueba_cab_intercambio_nodo.cpp
  tests/prueba_lados_de_nodo.cpp
  tests/prueba_intercambio_nodo.cpp
  tests/prueba_cab_nodo_del_servidor.cpp
  tests/prueba_nodo_salida.cpp
  tests/prueba_servidor_nodo.cpp
  tests/prueba_directorio_reportes.cpp
  tests/prueba_directorio_mensajes.cpp
  tests/prueba_directorio_lista.cpp
  tests/prueba_directorio_partes.cpp
  tests/prueba_base_red.cpp
  tests/prueba_base32.cpp
  tests/prueba_cadena.cpp
  tests/prueba_caminos.cpp
  tests/prueba_huella_lenta.cpp
  tests/prueba_puente.cpp
  tests/prueba_servidor_relay.cpp
  tests/prueba_enlaces.cpp
  tests/prueba_saludo_comprobacion.cpp
  tests/prueba_cab_directorio.cpp
  tests/prueba_cab_plegado.cpp
  tests/prueba_cab_plegado_tabla.cpp
  tests/prueba_combinaciones.cpp
  tests/prueba_conexion.cpp
  tests/prueba_conexion_relay.cpp
  tests/prueba_conexion_invitacion.cpp
  tests/prueba_servidor_real_invitaciones.cpp
  tests/prueba_invitacion.cpp
  tests/prueba_69_programa_aceptables.cpp
  tests/prueba_invitacion_relay.cpp
  tests/prueba_motivos_nuevos.cpp
  tests/prueba_config_seguridad.cpp
  tests/prueba_contrasena.cpp
  tests/prueba_crear_con_red.cpp
  tests/prueba_dtls.cpp
  tests/prueba_enchufes_del_servidor.cpp
  tests/prueba_entrar.cpp
  tests/prueba_estres.cpp
  tests/prueba_guardados.cpp
  tests/prueba_guardados_directorios.cpp
  tests/prueba_guardados_respuesta.cpp
  tests/prueba_bajadas_guardadas.cpp
  tests/prueba_hostear.cpp
  tests/prueba_hostear_formato.cpp
  tests/prueba_hostear_lista_formato.cpp
  tests/prueba_gsl.cpp
  tests/prueba_huella.cpp
  tests/prueba_identidad.cpp
  tests/prueba_invitaciones.cpp
  tests/prueba_imgui.cpp
  tests/prueba_libwebp.cpp
  tests/prueba_mbedtls.cpp
  tests/prueba_mi_identidad.cpp
  tests/prueba_motor_voz.cpp
  tests/prueba_mudanza.cpp
  tests/prueba_niveles.cpp
  tests/prueba_miniaudio.cpp
  tests/prueba_miniupnpc.cpp
  tests/prueba_modem_de_prueba.cpp
  tests/prueba_upnp.cpp
  tests/prueba_de_puerto.cpp
  tests/prueba_firewall.cpp
  tests/prueba_carga_diferida.cpp
  tests/prueba_sin_administrador.cpp
  tests/prueba_firewall_y_relay.cpp
  tests/prueba_opus.cpp
  tests/prueba_pantallas.cpp
  tests/prueba_pantallas_relay.cpp
  tests/prueba_pantallas_red.cpp
  tests/prueba_pantallas_directorios.cpp
  tests/prueba_pantallas_ajustes_directorios.cpp
  tests/prueba_cab_ajustes_directorios.cpp
  tests/prueba_pantallas_prueba_directorio.cpp
  tests/prueba_pantallas_lista.cpp
  tests/prueba_hostear_lista.cpp
  tests/prueba_hostear_lista_dibujo.cpp
  tests/prueba_hostear_lista_directorios.cpp
  tests/prueba_hostear_lista_directorios_filas.cpp
  tests/prueba_hostear_lista_directorios_dibujo.cpp
  tests/prueba_hostear_red.cpp
  tests/prueba_pedido_por_directorio.cpp
  tests/prueba_invitar.cpp
  tests/prueba_explorar.cpp
  tests/prueba_pantallas_explorar_pestanas.cpp
  tests/prueba_pantallas_explorar_publicos.cpp
  tests/prueba_pantallas_explorar_barra.cpp
  tests/prueba_pantallas_explorar_guardados.cpp
  tests/prueba_pantallas_explorar_detalle.cpp
  tests/prueba_pantallas_explorar_filas.cpp
  tests/prueba_pantallas_explorar_estado.cpp
  tests/prueba_enlace_del_programa.cpp
  tests/prueba_programa_relay.cpp
  tests/prueba_ventana_repintar.cpp
  tests/prueba_pedidos.cpp
  tests/prueba_pedidos_de_red.cpp
  tests/prueba_esperar_prueba_origen.cpp
  tests/prueba_plegado.cpp
  tests/prueba_nombre_de_fabrica.cpp
  tests/prueba_permisos.cpp
  tests/prueba_piezas.cpp
  tests/prueba_proceso.cpp
  tests/prueba_proteccion.cpp
  tests/prueba_relay_sin_upnp.cpp
  tests/prueba_cab_consola.cpp
  tests/prueba_consola_relay.cpp
  tests/prueba_relay_opciones_de_prueba.cpp
  tests/prueba_relay_consulta_cuerpo.cpp
  tests/prueba_relay_saludar.cpp
  tests/prueba_firewall_sin_udp.cpp
  tests/prueba_cab_opciones_directorio.cpp
  tests/prueba_cab_topes_directorio.cpp
  tests/prueba_topes_directorio_falta.cpp
  tests/prueba_directorio_base_indice.cpp
  tests/prueba_plegado_alfabetos.cpp
  tests/prueba_directorio_opciones.cpp
  tests/prueba_cab_registro_directorio.cpp
  tests/prueba_cab_libro_piezas.cpp
  tests/prueba_directorio_topes_fichas.cpp
  tests/prueba_directorio_topes_lista.cpp
  tests/prueba_directorio_nombres_guardar.cpp
  tests/prueba_directorio_nombres_revisar.cpp
  tests/prueba_directorio_nombres_cero.cpp
  tests/prueba_directorio_libro_caminos.cpp
  tests/prueba_cab_libro.cpp
  tests/prueba_directorio_libro.cpp
  tests/prueba_directorio_libro_anotar.cpp
  tests/prueba_directorio_libro_reemplazo.cpp
  tests/prueba_directorio_libro_comprobar.cpp
  tests/prueba_directorio_libro_vencer.cpp
  tests/prueba_directorio_libro_foto.cpp
  tests/prueba_cab_resolutor.cpp
  tests/prueba_directorio_resolutor.cpp
  tests/prueba_cab_comprobaciones.cpp
  tests/prueba_directorio_comprobar_topes.cpp
  tests/prueba_directorio_comprobar.cpp
  tests/prueba_directorio_registro.cpp
  tests/prueba_cab_consultas_directorio.cpp
  tests/prueba_directorio_consultas_anotar.cpp
  tests/prueba_directorio_consultas_lista.cpp
  tests/prueba_directorio_consultas_prueba.cpp
  tests/prueba_directorio_consultas.cpp
  tests/prueba_cab_directorio_programa.cpp
  tests/prueba_directorio_programa.cpp
  tests/prueba_directorio_aceptar.cpp
  tests/prueba_directorio_aceptar_ceder.cpp
  tests/prueba_estres_directorio.cpp
  tests/prueba_directorio_vuelta.cpp
  tests/prueba_directorio_vuelta_comprobar.cpp
  tests/prueba_directorio_tareas.cpp
  tests/prueba_directorio_correr.cpp
  tests/prueba_cab_arranque_directorio.cpp
  tests/prueba_directorio_arranque.cpp
  tests/prueba_directorio_exe.cpp
  tests/prueba_directorio_rev_1.cpp
  tests/prueba_directorio_rev_2.cpp
  tests/prueba_directorio_rev_3.cpp
  tests/prueba_directorio_rev_4.cpp
  tests/prueba_directorio_rev_6.cpp
  tests/prueba_directorio_rev_7.cpp
  tests/prueba_directorio_rev_8.cpp
  tests/prueba_protocolo.cpp
  tests/prueba_relay.cpp
  tests/prueba_71_puertos_seguidos.cpp
  tests/prueba_relay_formatos.cpp
  tests/prueba_relay_partes.cpp
  tests/prueba_69_relay_registro.cpp
  tests/prueba_69_relay_codigos.cpp
  tests/prueba_firmas_relay.cpp
  tests/prueba_relay_elegido.cpp
  tests/prueba_lista_de_relays.cpp
  tests/prueba_probar_por_directorio.cpp
  tests/prueba_lista_de_directorios.cpp
  tests/prueba_cab_lista_de_directorios.cpp
  tests/prueba_lista_guardada.cpp
  tests/prueba_explorar_publicos_hilo.cpp
  tests/prueba_explorar_publicos_vuelta.cpp
  tests/prueba_explorar_publicos.cpp
  tests/prueba_busqueda_publica_guardados.cpp
  tests/prueba_busqueda_publica.cpp
  tests/prueba_ping_por_relay.cpp
  tests/prueba_ping_de_explorar.cpp
  tests/prueba_lista_del_directorio.cpp
  tests/prueba_lista_del_directorio_respuesta.cpp
  tests/prueba_reportes_guardados.cpp
  tests/prueba_reportar_inicio.cpp
  tests/prueba_reportar_control_red.cpp
  tests/prueba_reportar_control.cpp
  tests/prueba_reportar_mios.cpp
  tests/prueba_reportar_dibujo.cpp
  tests/prueba_buzon_en_curso.cpp
  tests/prueba_envio_de_reportes_red.cpp
  tests/prueba_reportes_datos.cpp
  tests/prueba_reportes_plan.cpp
  tests/prueba_reportes_previa.cpp
  tests/prueba_reportes_texto.cpp
  tests/prueba_reportes_armar.cpp
  tests/prueba_limpiar_registro_privadas.cpp
  tests/prueba_limpiar_registro_red.cpp
  tests/prueba_limpiar_registro_ipv6.cpp
  tests/prueba_limpiar_registro.cpp
  tests/prueba_registro_del_programa_linea.cpp
  tests/prueba_registro_del_programa.cpp
  tests/prueba_codigo_por_relay.cpp
  tests/prueba_envio_de_reportes.cpp
  tests/prueba_transferencias.cpp
  tests/prueba_tipos.cpp
  tests/prueba_velocidad.cpp
  tests/prueba_almacen.cpp
  tests/prueba_archivos.cpp
  tests/prueba_archivos_por_relay.cpp
  tests/prueba_qr.cpp
  tests/prueba_red.cpp
  tests/prueba_69_comun_mapeada.cpp
  tests/prueba_red_local.cpp
  tests/prueba_registro.cpp
  tests/prueba_respaldo.cpp
  tests/prueba_rnnoise.cpp
  tests/prueba_sala.cpp
  tests/prueba_servidor_red.cpp
  tests/prueba_servidor_prueba_origen.cpp
  tests/prueba_sesion_lista.cpp
  tests/prueba_puente_ms_al_relay.cpp
  tests/prueba_servidor_comprobacion_plazo.cpp
  tests/prueba_servidor_comprobacion.cpp
  tests/prueba_anotaciones_arreglos.cpp
  tests/prueba_comprobacion_arreglos.cpp
  tests/prueba_servidor_ping_publico.cpp
  tests/prueba_puente_relay_ms.cpp
  tests/prueba_servidor_lista.cpp
  tests/prueba_servidor_lista_carga.cpp
  tests/prueba_lista_publica.cpp
  tests/prueba_lista_tiempos.cpp
  tests/prueba_respuesta_al_directorio.cpp
  tests/prueba_en_segundo_plano.cpp
  tests/prueba_consulta_al_directorio_leer.cpp
  tests/prueba_consulta_al_directorio.cpp
  tests/prueba_anotaciones_reglas.cpp
  tests/prueba_anotaciones.cpp
  tests/prueba_anotaciones_vuelta.cpp
  tests/prueba_anotaciones_estado.cpp
  tests/prueba_crear_lista.cpp
  tests/prueba_servidor_invitaciones.cpp
  tests/prueba_69_servidor_invitaciones.cpp
  tests/prueba_69_puerto_guardado.cpp
  tests/prueba_69_puerto_exe.cpp
  tests/prueba_69_ip_publica.cpp
  tests/prueba_69_servidor_upnp.cpp
  tests/prueba_servidor_voz_renovar.cpp
  tests/prueba_sesion.cpp
  tests/prueba_sesion_red.cpp
  tests/prueba_sobre.cpp
  tests/prueba_sonidos.cpp
  tests/prueba_speexdsp.cpp
  tests/prueba_sqlite.cpp
  tests/prueba_stb_image.cpp
  tests/prueba_texto.cpp
  tests/prueba_totp.cpp
  tests/prueba_arranque.cpp
  tests/prueba_limpieza.cpp
  tests/prueba_llave.cpp
  tests/prueba_voz_servidor.cpp
  tests/prueba_textos.cpp
  tests/prueba_utf.cpp
  tests/datos.rc
  src/client/ventrik.rc)
target_link_libraries(ventrik_pruebas PRIVATE
  ventrik_relay_base ventrik_servidor_base ventrik_directorio_base ventrik_interfaz ventrik_carga_diferida doctest
  argon2 gsl imgui imgui_null libwebp mbedtls miniaudio miniupnpc opus
  rnnoise speexdsp sqlite stb_image miniz qrcodegen)
target_sources(ventrik_pruebas PRIVATE tests/prueba_comprimidos.cpp)
target_sources(ventrik_pruebas PRIVATE tests/prueba_bajados_tipos.cpp tests/prueba_bajados.cpp)
target_sources(ventrik_pruebas PRIVATE tests/prueba_motor_de_archivos.cpp tests/prueba_hilo_de_archivos.cpp
               tests/prueba_descargas.cpp)
add_dependencies(ventrik_pruebas clamav_falso)
add_dependencies(ventrik_pruebas ventrik_servidor ventrik_relay ventrik_directorio)
add_test(NAME pruebas COMMAND ventrik_pruebas)
target_sources(ventrik_cliente_base PRIVATE src/client/probar_desde_internet.cpp)
target_sources(ventrik_interfaz PRIVATE src/client/ui/hostear_red.cpp)
target_sources(ventrik_cliente_base PRIVATE src/client/prueba_en_curso.cpp)
target_sources(ventrik_interfaz PRIVATE src/client/ui/hostear_internet.cpp)
target_sources(ventrik_interfaz PRIVATE src/client/ui/hostear_lista.cpp)
target_sources(ventrik_interfaz PRIVATE src/client/ui/hostear_lista_dibujo.cpp)
target_sources(ventrik_interfaz PRIVATE src/client/ui/hostear_lista_directorios.cpp)
target_sources(ventrik_interfaz PRIVATE src/client/ui/hostear_lista_directorios_filas.cpp)
target_sources(ventrik_interfaz PRIVATE src/client/ui/hostear_lista_directorios_dibujo.cpp)
