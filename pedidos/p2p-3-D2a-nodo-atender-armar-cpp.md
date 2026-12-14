# Pedido p2p-3-D2a: `src/server/nodo_atender_armar.cpp` (archivo nuevo)

Lista de PC a PC, paso 3: el servidor como nodo. Lo que hace el servidor cuando OTRO nodo lo llama: el 126 (`nodo_hola`) llega en el estado `saludando`, en lugar del `hola` de un usuario; si se acepta, la conexión pasa a `Estado::nodo` y cada marco siguiente (127 a 131) llega por `recibir`. Esta clase no conoce `Servidor` ni sus conexiones: trabaja por id de conexión y devuelve los bytes ya armados (marcos completos) para que el servidor los encole. Los datos vienen de otra PC: el cuerpo del 126 pasa por el `Lector` y por `leer`, que valida cada longitud; los demás marcos los valida `IntercambioDeNodo::recibir` (ya escrito).

Archivo nuevo: `src/server/nodo_atender_armar.cpp`, en `namespace ventrik::servidor`. Define SOLO estas funciones de `NodoDelServidor`: el constructor, `subir` y `armar`. Las demás no se escriben: `atender_hola`, `recibir`, `sigue` y `soltar` (pedido p2p-3-D2, en `nodo_atender.cpp`); `atender`, `socket_de_salida`, `salida_quiere_escribir`, `mandar_salida`, `seguir_salida`, `terminar_salida` y `vaciar` (pedido p2p-3-D3). Empieza con `#include "server/nodo_del_servidor.h"`, después `#include "common/protocol/directorio_mensajes.h"` y `#include "common/protocol/pedidos.h"`, y solo los `#include <...>` de la biblioteca estándar que use (`<algorithm>`, `<utility>`). Tiene que entrar en 40 líneas. La prueba de este pedido solo compila: seguí al pie de la letra lo de abajo.

La cabecera (pedido p2p-3-D1) ya existe; esto es lo que importa (dentro de `namespace ventrik::servidor`):

```cpp
struct OpcionesDeNodo {
  std::vector<protocolo::RelayConocido> puertas;
  std::chrono::milliseconds cada{300000};
  std::size_t a_la_vez = 4;
  std::size_t a_la_vez_por_ip = 1;
  double intercambios_por_ip = 2;
  std::chrono::seconds ventana_por_ip{600};
  double intercambios_por_minuto = 20;
  std::size_t subida_por_minuto = 2097152;
  protocolo::TopesDeIntercambio intercambio;
  protocolo::ComprobadorDeNodo comprobador;
};

enum class HolaDeNodo : std::uint8_t { atendido, negar, cerrar, falla };
enum class PasoDeNodo : std::uint8_t { sigue, listo, cortar, falla };

class NodoDelServidor {
 public:
  NodoDelServidor(const cifrado::Huella::Bytes& propia, OpcionesDeNodo opciones);
  HolaDeNodo atender_hola(std::uint32_t id, const red::Direccion& origen, gsl::span<const std::uint8_t> cuerpo,
                          bool es_nodo, std::uint64_t fecha, Instante ahora, std::vector<std::uint8_t>& salida);
  PasoDeNodo recibir(std::uint32_t id, std::uint16_t tipo, gsl::span<const std::uint8_t> cuerpo, std::uint64_t fecha,
                     Instante ahora, std::vector<std::uint8_t>& salida);
  bool sigue(std::uint32_t id, Instante ahora);
  void soltar(std::uint32_t id);
  ...
 private:
  struct Entrante {
    std::unique_ptr<protocolo::IntercambioDeNodo> intercambio;
    IpDeTope ip{};
  };
  bool subir(std::size_t bytes, Instante ahora);
  bool armar(const std::vector<protocolo::MarcoDeNodo>& marcos, Instante ahora, std::vector<std::uint8_t>& salida);
  ...
  OpcionesDeNodo opciones_;
  protocolo::ListaDeNodo lista_;
  protocolo::LibretaDeNodos libreta_;
  TopePorIp tope_;
  std::map<std::uint32_t, Entrante> entrantes_;
  ...
  Instante ventana_{};
  std::size_t subido_ = 0;
};
```

## Lo que se usa (ya existe; no escribir nada de esto)

- `protocolo::NodoHola` (126, 526 bytes fijos) y `void leer(Lector&, NodoHola&)` (`common/protocol/nodo_mensajes.h`). `protocolo::Lector lector(cuerpo); leer(lector, hola);` y `lector.terminado()` es verdadero solo si leyó bien y no sobró nada.
- `protocolo::IntercambioDeNodo(ListaDeNodo&, const red::Direccion& quien, TopesDeIntercambio)`; `std::vector<MarcoDeNodo> empezar_atendiendo(const NodoHola&, std::uint64_t fecha, InstanteDeNodo ahora)`; `std::vector<MarcoDeNodo> recibir(TipoMensaje, gsl::span<const std::uint8_t>, std::uint64_t fecha, InstanteDeNodo ahora)`; `bool revisar_plazos(InstanteDeNodo ahora)` (devuelve si quedó cortado); `bool terminado() const`; `bool cortado() const`; `CorteDeNodo corte() const`. `InstanteDeNodo` es el mismo tipo que `Instante` (`std::chrono::steady_clock::time_point`).
- `protocolo::MarcoDeNodo { TipoMensaje tipo; std::vector<std::uint8_t> cuerpo; }`.
- `enum class CorteDeNodo : std::uint8_t { ninguno, protocolo, reloj, mal_hecho, fuera_de_orden, no_pedido, bytes, tiempo, quieto };`
- `[[nodiscard]] bool protocolo::armar_marco(std::uint16_t tipo, gsl::span<const std::uint8_t> cuerpo, std::vector<std::uint8_t>& salida)`: AGREGA al final de `salida` la cabecera y el cuerpo.
- `template <typename Mensaje> [[nodiscard]] bool protocolo::armar_mensaje(const Mensaje&, std::vector<std::uint8_t>& salida)` (`pedidos.h`): igual, con `Mensaje::kTipo`.
- `protocolo::DirectorioNegado { TipoMensaje pedido; MotivoDirectorio motivo = MotivoDirectorio::no_permitido; std::uint32_t segundos_de_espera; }` (122, `directorio_mensajes.h`).
- `TopePorIp(double rafaga_por_ip, double por_segundo_por_ip, double rafaga_total, double por_segundo_total, std::size_t maximo_ips, std::uint16_t puerto_minimo)` y `bool tomar(const red::Direccion& origen, Instante ahora)` (`server/lista_publica.h`).
- `IpDeTope ip_de_tope(const red::Direccion&)` (`server/proteccion.h`; IPv6 por /64).

## Qué hace cada función


**Constructor:** inicializa `opciones_(std::move(opciones))` y `tope_(opciones_.intercambios_por_ip, opciones_.intercambios_por_ip / static_cast<double>(opciones_.ventana_por_ip.count()), opciones_.intercambios_por_minuto, opciones_.intercambios_por_minuto / 60.0, 4096, 0)` en la lista de inicialización (en ese orden: `opciones_` está declarado antes que `tope_`). En el cuerpo: `libreta_.propia = propia;`. Nada más (la lista y la libreta arrancan vacías; sin puertas de fábrica).

**`subir(bytes, ahora)`** (subida total por minuto, entrantes y saliente juntos): si `ahora - ventana_ >= std::chrono::minutes(1)`: `ventana_ = ahora; subido_ = 0;`. Si `bytes > opciones_.subida_por_minuto - subido_` devuelve `false` sin sumar (así `subido_` nunca pasa del tope). Si no, `subido_ += bytes` y devuelve `true`.

**`armar(marcos, ahora, salida)`:** por cada marco, en orden: arma en un vector local `bytes` con `protocolo::armar_marco(static_cast<std::uint16_t>(marco.tipo), marco.cuerpo, bytes)`; si falla, o si `!subir(bytes.size(), ahora)`, devuelve `false`. Si no, agrega `bytes` al final de `salida`. Al terminar devuelve `true`.

## Reglas del área (docs/invariantes.md)

- **Las conexiones de nodo no le quitan lugar a los usuarios:** cupo propio (4 a la vez en total, 1 por IP, 2 intercambios cada 10 min por IP —IPv6 por /64— y 20 por minuto en total, con `TopePorIp`). Un 126 bien hecho nunca devuelve `falla`: si no hay lugar, `negar` (122) o `cerrar`. Solo un 126 mal hecho, un id repetido o un intercambio que se corta por `mal_hecho`, `fuera_de_orden` o `no_pedido` devuelven `falla`.
- **Con el relay en uso el servidor nunca es nodo** y **La versión clásica nunca es nodo:** con `es_nodo` falso se niega siempre (lo calcula el servidor con `puede_ser_nodo`).
- **El intercambio de nodo solo acepta lo pedido y no se queda quieto:** todo lo que manda el nodo (127 a 131) pasa por `subir`; sin lugar, se corta. Los topes y plazos usan `Instante`, nunca `fecha`: `fecha` va solo a `empezar_atendiendo` y `recibir` (fichas y reloj).
- **En los cajones los topes cuentan por la dirección de la ficha** y **Por cajón solo viaja una ficha comprobada:** los cumple `ListaDeNodo`; las fichas entran solo por `IntercambioDeNodo` (que usa `admitir_ficha`). Este archivo no toca `lista_.fichas`.
- **La libreta guarda solo nodos públicos que contestaron directo:** quien llama NO se anota en la libreta (solo se anota a quien contestó una salida propia, en D3). Este archivo no toca `libreta_` más que en el constructor.
- Protocolo: todo cuerpo pasa por el `Lector` y su `leer`; nunca un struct tal como está en memoria.

## Reglas de código

- Sin comentarios. Nada de `// namespace` al cerrar.
- Prohibido `memcpy`, `strcpy`, `sprintf`, `new`, `delete` y `reinterpret_cast`: `std::vector`, `std::make_unique`, `std::count_if`.
- No leer la hora adentro: `fecha` y `ahora` llegan como argumentos.
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX: `static_cast` en toda conversión que achique, nada de comparar con signo contra sin signo, nada de variables ni parámetros sin usar.
- Lo más corto posible; sin líneas vacías de más.

## Qué no hacer

- No tocar ningún otro archivo ni agregar funciones a la cabecera.
- No escribir `atender`, `socket_de_salida`, `salida_quiere_escribir`, `mandar_salida`, `seguir_salida`, `terminar_salida` ni `vaciar` (son del pedido p2p-3-D3).
- No anotar en la libreta a quien llama ni contactar ninguna dirección.
- Devolvé `src/server/nodo_atender_armar.cpp` entero.
