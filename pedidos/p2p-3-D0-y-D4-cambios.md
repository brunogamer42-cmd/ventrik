# Cambios masticados p2p-3-D0, D4a y D4b (los escribe Claude como JSON para `tools/aplicar_cambio.py`)

Textos viejos copiados del archivo real (2026-12-14). `src/` usa CRLF: al pasarlos al JSON, cada salto de línea es `\r\n`. Cada bloque `viejo` aparece una sola vez en su archivo.

Orden: D1 (cabecera, combo) → **D0** → D2 → D3 (combos) → **D4a** → **D4b**. D0 va después de D1 porque `Opciones` usa `OpcionesDeNodo` y el saludo usa `kMaximoCuerpoSaludoDeNodo` (los dos de `server/nodo_del_servidor.h`).

Reglas del área copiadas (docs/invariantes.md): **Las conexiones de nodo no le quitan lugar a los usuarios** (cupo propio; un 126 bien hecho no cuenta como falla; solo `HolaDeNodo::falla` / `PasoDeNodo::falla` llaman a `falla`). **Con el relay en uso el servidor nunca es nodo** y **La versión clásica nunca es nodo** (`protocolo::puede_ser_nodo(opciones_.clasica, config_red_, config_lista_)` en los dos lugares; con falso, `nodo_.atender` corta todo y vacía la lista). **Con el relay en uso la ficha va por el relay** (sin `es_nodo` no hay salida directa). **La prueba de trabajo no frena la voz / Con el directorio caído el servidor anda igual** (todo en la vuelta de red, sin esperar).

## D0 (servidor.h y servidor.cpp; 13 líneas)

1. `src/server/servidor.h`
   - viejo: `#include "server/contrasena.h"` + salto + `#include "server/permisos.h"`
   - nuevo: `#include "server/contrasena.h"` + salto + `#include "server/nodo_del_servidor.h"` + salto + `#include "server/permisos.h"`
2. `src/server/servidor.h`
   - viejo:
     ```
       std::chrono::milliseconds tiempo_para_comprobacion{5000};
     };
     ```
   - nuevo:
     ```
       std::chrono::milliseconds tiempo_para_comprobacion{5000};
     #ifdef VENTRIK_CLASICA
       bool clasica = true;
     #else
       bool clasica = false;
     #endif
       OpcionesDeNodo nodo;
     };
     ```
3. `src/server/servidor.cpp`
   - viejo: `enum class Estado { cifrando, saludando, presentando, comprobando, conectada, cerrando, archivos };`
   - nuevo: `enum class Estado { cifrando, saludando, presentando, comprobando, conectada, cerrando, archivos, nodo };`
4. `src/server/servidor.cpp`
   - viejo: `  protocolo::Ensamblador ensamblador{protocolo::kMaximoCuerpoSaludo};`
   - nuevo: `  protocolo::Ensamblador ensamblador{kMaximoCuerpoSaludoDeNodo};`
   - (el 126 mide 526 B y el tope del saludo era 64: sin esto el ensamblador lo corta como error y cuenta falla. El `hola` de usuario lo sigue validando `leer_hola`, de largo fijo.)
5. `src/server/servidor.cpp`
   - viejo:
     ```
         case Estado::archivos:
           return;
     ```
   - nuevo:
     ```
         case Estado::archivos:
         case Estado::nodo:
           return;
     ```

Prueba de D0: compila y pasan `CabNodoDelServidor*` y `ServidorLista*` (nada cambia de comportamiento).

## D4a (servidor.h y servidor.cpp; 37 líneas)

1. `src/server/servidor.h` (último miembro; `identidad_` y `opciones_` están declarados antes, en las líneas 358-359)
   - viejo:
     ```
       Instante revisar_lista_{};
     };
     ```
   - nuevo:
     ```
       Instante revisar_lista_{};
       NodoDelServidor nodo_{identidad_.huella().bytes(), opciones_.nodo};
     };
     ```
2. `src/server/servidor.cpp`
   - viejo:
     ```
     void Servidor::atender_hola(Conexion& conexion, const protocolo::Marco& marco) {
       std::optional<protocolo::Hola> hola;
     ```
   - nuevo:
     ```
     void Servidor::atender_hola(Conexion& conexion, const protocolo::Marco& marco) {
       if (marco.tipo == static_cast<std::uint16_t>(TipoMensaje::nodo_hola)) {
         std::vector<std::uint8_t> salida;
         conexion.id = proximo_id_++;
         const auto paso = nodo_.atender_hola(conexion.id, conexion.origen, marco.cuerpo,
                                              protocolo::puede_ser_nodo(opciones_.clasica, config_red_, config_lista_),
                                              fecha_de_nodo(), Reloj::now(), salida);
         if (paso == HolaDeNodo::falla) {
           falla(conexion.origen);
           conexion.terminar = true;
           return;
         }
         if (!salida.empty()) {
           encolar_bytes(conexion, salida);
         }
         if (paso == HolaDeNodo::atendido) {
           conexion.estado = Estado::nodo;
           conexion.ensamblador.cambiar_maximo(protocolo::kMaximoCuerpoNodo);
         } else {
           cerrar_con_respuesta(conexion);
         }
         return;
       }
       std::optional<protocolo::Hola> hola;
     ```
3. `src/server/servidor.cpp` (deshace el punto 5 de D0)
   - viejo:
     ```
         case Estado::archivos:
         case Estado::nodo:
           return;
     ```
   - nuevo:
     ```
         case Estado::archivos:
           return;
         case Estado::nodo: {
           std::vector<std::uint8_t> salida;
           const auto paso = nodo_.recibir(conexion.id, marco.tipo, marco.cuerpo, fecha_de_nodo(), Reloj::now(), salida);
           if (!salida.empty()) {
             encolar_bytes(conexion, salida);
           }
           if (paso == PasoDeNodo::falla) {
             falla(conexion.origen);
           }
           if (paso == PasoDeNodo::falla || paso == PasoDeNodo::cortar) {
             conexion.terminar = true;
           } else if (paso == PasoDeNodo::listo) {
             cerrar_con_respuesta(conexion);
           }
           return;
         }
     ```

## D4b (servidor.cpp y servidor_lista.cpp; 17 líneas)

1. `src/server/servidor.cpp` (plazos de los entrantes; `despues` es `Reloj::time_point`, `Reloj = std::chrono::steady_clock`)
   - viejo:
     ```
           } else if (conexion->estado == Estado::conectada &&
                      despues - conexion->ultimo_dato > opciones_.inactividad) {
             avisar(Evento::sin_respuesta, *conexion);
             conexion->terminar = true;
           }
     ```
   - nuevo:
     ```
           } else if (conexion->estado == Estado::conectada &&
                      despues - conexion->ultimo_dato > opciones_.inactividad) {
             avisar(Evento::sin_respuesta, *conexion);
             conexion->terminar = true;
           } else if (conexion->estado == Estado::nodo && !nodo_.sigue(conexion->id, despues)) {
             conexion->terminar = true;
           }
     ```
2. `src/server/servidor.cpp`
   - viejo:
     ```
     void Servidor::quitar_terminadas() {
       std::vector<std::uint32_t> se_fueron;
       for (const auto& conexion : conexiones_) {
     ```
   - nuevo:
     ```
     void Servidor::quitar_terminadas() {
       std::vector<std::uint32_t> se_fueron;
       for (const auto& conexion : conexiones_) {
         if (conexion->terminar && conexion->estado == Estado::nodo) {
           nodo_.soltar(conexion->id);
         }
     ```
3. `src/server/servidor.cpp` (el socket de la salida entra al `select`)
   - viejo:
     ```
         for (const red::Socket* socket : anotaciones_.para_escribir()) {
           FD_SET(static_cast<SOCKET>(socket->get()), &escritura);
         }
     ```
   - nuevo:
     ```
         for (const red::Socket* socket : anotaciones_.para_escribir()) {
           FD_SET(static_cast<SOCKET>(socket->get()), &escritura);
         }
         if (const red::Socket* socket = nodo_.socket_de_salida()) {
           FD_SET(static_cast<SOCKET>(socket->get()), &lectura);
           if (nodo_.salida_quiere_escribir()) {
             FD_SET(static_cast<SOCKET>(socket->get()), &escritura);
           }
         }
     ```
4. `src/server/servidor_lista.cpp` (final de `atender_lista`, que no tiene ningún `return` antes)
   - viejo:
     ```
         avisar_(evento, aviso.donde, detalle);
       }
     }
     ```
   - nuevo:
     ```
         avisar_(evento, aviso.donde, detalle);
       }
       nodo_.atender(protocolo::puede_ser_nodo(opciones_.clasica, config_red_, config_lista_), fecha_de_nodo(), ahora);
     }
     ```

`servidor_red.cpp` no cambia: `atender_red` ya llama a `atender_lista(ahora)` en cada vuelta.

Prueba de D4a+D4b: `ServidorNodo*`, `NodoSalida*`, `ServidorLista*`, `ServidorRed*`, `Servidor*` en las dos versiones.

## Agregado por Claude (revisión): cupo propio de los nodos al aceptar
`src/server/servidor.cpp:718` rechaza una conexión nueva con `conexiones_.size() >= opciones_.conexiones_maximas`, antes de saber si es usuario o nodo: así los nodos usan lugar de usuarios. En D4 (o un D4c): el tope al aceptar pasa a `opciones_.conexiones_maximas + opciones_.nodo.a_la_vez`, y el recorte por `FD_SETSIZE` de la línea 318-319 resta también `opciones_.nodo.a_la_vez`. La prueba `ServidorNodoNodoLlenoNoFrenaEntradaDeUsuarios` pone `conexiones_maximas = 1` para comprobarlo.
