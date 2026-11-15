# 67-15: la prueba de «Probar desde internet» en su hilo corto (src/client/prueba_en_curso.cpp, nuevo)

Devolvé `src/client/prueba_en_curso.cpp` entero. Es nuevo y define **solo** los métodos de `PruebaEnCurso` (declarada en `src/client/probar_desde_internet.h`). `probar_desde_internet` ya existe en otro archivo: no la definas. Seguí el molde de `BusquedaRedLocal` (src/client/busqueda_red_local.cpp: constructor, destructor, `empezar` con `try`/`catch (const std::system_error&)` al crear el hilo).

## Includes
`"client/probar_desde_internet.h"`, después `<chrono>`, `<system_error>`, `<utility>`, `<vector>`, y después `"client/mis_servidores.h"`, `"common/protocol/hostear.h"`. Todo en `namespace ventrik::cliente {`.

## Métodos
- Constructor: guarda `al_terminar` en `al_terminar_` (con `std::move`).
- Destructor: `parar();`.
- `empezar(PedidoDePrueba pedido)`: si `probando_` → `false`. Si `hilo_.joinable()` → `join()`. `cortar_ = false; cancelar_.vaciar();` y borra `resultado_` bajo `candado_`. `probando_ = true;` y crea el hilo con `[this, pedido = std::move(pedido)] { trabajar(pedido); }` dentro de `try`; en el `catch (const std::system_error&)`: `probando_ = false; return false;`. Devuelve `true`.
- `cancelar()`: `cortar_ = true; cancelar_.despertar();`.
- `parar()`: `cancelar();` y `if (hilo_.joinable()) hilo_.join();`.
- `resultado()`: bajo `candado_`, `return std::exchange(resultado_, std::nullopt);`.
- `trabajar(const PedidoDePrueba& pedido)`:
  1. Si `pedido.pedir_firewall`: `auto permiso = pedir_firewall(pedido.puerto, pedido.publicas);` y, si hay, `while (!cortar_ && !permiso->esperar(std::chrono::milliseconds(100))) {}`.
  2. `std::optional<ProcesoDelServidor> servidor;` y `AbrirPuerto abrir = pedido.abrir;`. Si `!abrir`, se le asigna la lambda `abrir = [&](const protocolo::NumeroDePrueba& numero, const red::Direccion& relay) -> std::optional<protocolo::EstadoUpnp> { ... }`:
     - `protocolo::PedidoProbarPuerto datos; datos.puerto = pedido.puerto; datos.upnp = pedido.upnp; datos.numero = numero; datos.relays = {relay};`
     - `servidor = ProcesoDelServidor::lanzar_con_salida(exe_del_servidor(), {L"--probar-puerto", pedido.carpeta}, protocolo::armar_probar_puerto(datos));`
     - si no hay `servidor` → `std::nullopt`; `const auto byte = servidor->leer_byte();` si no hay byte o `*byte > static_cast<std::uint8_t>(protocolo::EstadoUpnp::fallo)` → `std::nullopt`; si no, `static_cast<protocolo::EstadoUpnp>(*byte)`.
  3. `auto hecho = cortar_ ? PruebaDesdeInternet{Alcance::sin_relay, std::nullopt, protocolo::EstadoUpnp::apagado} : probar_desde_internet(pedido.relay, pedido.puerto, abrir, kPlazoDeLaPrueba, &cancelar_.socket());`
  4. `if (servidor) servidor->terminar();`
  5. Bajo `candado_`: `resultado_ = std::move(hecho);`. Después `probando_ = false;` y `if (al_terminar_) al_terminar_();`.

## Reglas
Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete. Un solo hilo por prueba; nada de esperas fijas largas.

## Prueba
`tests/prueba_hostear_red.cpp`: «Prueba en curso*» y «Probar desde internet*».
