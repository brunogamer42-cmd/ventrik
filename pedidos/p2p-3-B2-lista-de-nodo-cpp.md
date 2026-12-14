# Pedido p2p-3-B2: `src/common/protocol/lista_de_nodo.cpp` (archivo nuevo)

Lista de PC a PC, paso 3: la lista de fichas de un nodo, en memoria. Este archivo admite fichas (con topes por la dirección de la ficha, por relay y por el nodo que las pasó, lo barato primero y la firma al final) y vence las viejas. Sin red, sin hilos, sin archivos y sin reloj: `fecha` (segundos de la PC, solo para las fechas de las fichas) y `ahora` (`InstanteDeNodo`, para los plazos) llegan como argumentos.

Archivo nuevo: `src/common/protocol/lista_de_nodo.cpp`, en `namespace ventrik::protocolo`. Define SOLO `admitir_ficha` (con su ayudante «misma dirección» en namespace anónimo). `topes_de_ficha` ya existe (archivo `lista_de_nodo_topes.cpp`): se llama, no se escribe. `destino_de` y `vencer_fichas` ya están en `lista_de_nodo_destino.cpp` (pedido p2p-3-B2a): se llama a `destino_de` de la cabecera, no se escribe de nuevo ni otro ayudante con ese nombre. `comprobar_fichas` va en otro archivo (p2p-3-B2b) y `cajon_de`, `resumenes`, `cajones_distintos`, `indice_de_cajon`, `que_me_falta` y `fichas_pedidas` en otro (p2p-3-B3): no escribirlas ni llamarlas. Empieza con `#include "common/protocol/lista_de_nodo.h"`, después `#include "common/protocol/libreta_nodos.h"`, y solo los `#include <...>` de la biblioteca estándar que use. Tiene que entrar en 80 líneas. La cabecera (pedido p2p-3-B1) ya existe y es esta (dentro de `namespace ventrik::protocolo`):

```cpp
using InstanteDeNodo = std::chrono::steady_clock::time_point;
using ResumenesDeNodo = std::array<std::uint64_t, kCajonesDeNodo>;

struct TopesDeNodo {
  std::size_t fichas = 2000;
  std::size_t por_cajon = kMaximoFichasPorCajon;
  std::size_t por_ip = 4;
  std::size_t por_red = 8;
  std::size_t por_relay = 32;
  std::size_t fallos_recordados = 256;
  std::size_t pendientes_por_red = 256;
  std::size_t comprobaciones_por_red = 8;
  std::size_t comprobaciones_por_minuto = 20;
  std::chrono::seconds espera_de_comprobacion{1800};
};

enum class EstadoDeFicha : std::uint8_t { sin_comprobar, comprobada, fallo };

struct FichaDeNodo {
  FichaFirmada ficha;
  EstadoDeFicha comprobacion = EstadoDeFicha::sin_comprobar;
  red::ClaveDeIp red_de_quien_la_paso{};
  InstanteDeNodo comprobada_en{};
};

struct DestinoDeNodo {
  red::ClaveDeIp ip{};
  std::string nombre;
};

inline bool operator<(const DestinoDeNodo& a, const DestinoDeNodo& b) {
  return std::tie(a.ip, a.nombre) < std::tie(b.ip, b.nombre);
}

inline bool operator==(const DestinoDeNodo& a, const DestinoDeNodo& b) {
  return std::tie(a.ip, a.nombre) == std::tie(b.ip, b.nombre);
}

struct HuellaYFecha {
  cifrado::Huella::Bytes huella{};
  std::uint64_t fecha = 0;
};

struct ListaDeNodo {
  TopesDeNodo topes;
  std::map<cifrado::Huella::Bytes, FichaDeNodo> fichas;
  ResumenesDeNodo resumen{};
  std::array<bool, kCajonesDeNodo> cambio{};
  std::map<DestinoDeNodo, InstanteDeNodo> comprobado_por_ip;
  std::map<DestinoDeNodo, std::vector<InstanteDeNodo>> comprobado_por_red;
  std::deque<InstanteDeNodo> comprobaciones;
};

enum class Admision : std::uint8_t {
  nueva,
  renovada,
  igual_o_vieja,
  lista_llena,
  cajon_lleno,
  tope_por_ip,
  tope_por_red,
  tope_por_relay,
  tope_de_pendientes,
  invalida
};

using ComprobadorDeNodo = std::function<bool(const FichaFirmada&)>;

DestinoDeNodo destino_de(const FichaPublica& publica, bool por_red);
Admision topes_de_ficha(const ListaDeNodo& lista, const FichaPublica& publica);
Admision admitir_ficha(ListaDeNodo& lista, const FichaFirmada& ficha, const red::Direccion& quien_la_paso,
                       std::uint64_t fecha, InstanteDeNodo ahora);
void vencer_fichas(ListaDeNodo& lista, std::uint64_t fecha);
std::size_t comprobar_fichas(ListaDeNodo& lista, const ComprobadorDeNodo& comprobador, InstanteDeNodo ahora);
std::size_t cajon_de(const cifrado::Huella::Bytes& huella);
ResumenesDeNodo resumenes(ListaDeNodo& lista, std::uint64_t fecha);
std::uint64_t cajones_distintos(const ResumenesDeNodo& mios, const ResumenesDeNodo& suyos);
std::vector<HuellaYFecha> indice_de_cajon(const ListaDeNodo& lista, std::size_t cajon);
std::vector<cifrado::Huella::Bytes> que_me_falta(const ListaDeNodo& lista, const std::vector<HuellaYFecha>& indice);
std::vector<FichaFirmada> fichas_pedidas(const ListaDeNodo& lista, const std::vector<cifrado::Huella::Bytes>& huellas);
```

## Lo que se usa (ya existe; no escribir nada de esto)

- `src/common/cifrado/huella.h:18`: `using Bytes = std::array<std::uint8_t, 32>;` (es un `std::array`: se compara con `==` y `<`).
- `src/common/red/red.h` (namespace `ventrik::red`):
  - línea 23: `struct Direccion { std::uint32_t ipv4 = 0; std::uint16_t puerto; Familia familia = Familia::ipv4; std::array<std::uint8_t, 16> ipv6{}; std::uint32_t zona = 0; };`
  - línea 21: `enum class Familia : std::uint8_t { ipv4 = 4, ipv6 = 6 };`
  - línea 31: `using ClaveDeIp = std::array<std::uint8_t, 16>;`
  - línea 53: `bool operator==(const Direccion& a, const Direccion& b);`
  - línea 56: `ClaveDeIp clave_de_ip(const Direccion& direccion);` (IPv4 queda como `::ffff:a.b.c.d`; IPv6 tal cual; sin puerto).
  - línea 57: `Direccion normalizada(const Direccion& direccion);` (pasa `::ffff:a.b.c.d` a IPv4).
- `src/common/protocol/libreta_nodos.h:38`: `red::ClaveDeIp red_del_nodo(const red::Direccion& direccion);` (la /24 en IPv4, la /48 en IPv6, sin puerto).
- `src/common/protocol/caminos.h:33`: `enum class TipoDeCamino : std::uint8_t { nombre = 1, ipv4 = 4, ipv6 = 6 };` y `:35` `struct Camino { TipoDeCamino tipo; red::Direccion direccion; std::string nombre; };`.
- `src/common/protocol/directorio_fichas.h:14`: `struct RelayDeFicha { Camino camino; cifrado::Huella::Bytes huella{}; };` y `:26` `struct FichaPublica { cifrado::Huella::Bytes huella{}; std::uint16_t version_de_protocolo; Ficha ficha; std::optional<red::Direccion> directo; std::optional<RelayDeFicha> relay; std::uint16_t ms_al_relay; };` (una ficha lleva `directo` o `relay`, nunca los dos).
- `src/common/protocol/ficha_firmada.h`: líneas 15-16 `kSegundosDeVidaDeFicha = 1800`, `kMargenDeRelojDeFicha = 7200`; línea 19 `struct FichaFirmada { cifrado::ClavePublica clave{}; std::uint64_t fecha = 0; FichaPublica publica; std::vector<std::uint8_t> firma; };`; línea 28 `bool es_ficha_firmada_valida(const FichaFirmada& ficha, std::uint64_t ahora);` (huella, firma, fecha y dirección pública; es lo caro: va último).

## Qué hace cada función

**`destino_de(publica, por_red)`** y **`vencer_fichas`**: ya existen (archivo `lista_de_nodo_destino.cpp`). `destino_de` devuelve un `DestinoDeNodo` comparable con `==`: IP sin puerto (IPv6 por /64) con `por_red == false`, la /24 o /48 con `por_red == true`, o el nombre del relay en minúscula. Usala tal cual.

**`admitir_ficha(lista, ficha, quien_la_paso, fecha, ahora)`**, en este orden (lo barato primero):
1. `huella = ficha.publica.huella`, `cajon = huella[0] >> 2`, `existente = lista.fichas.find(huella)`.
2. Si `existente` está y `existente->second.ficha.fecha >= ficha.fecha`, devuelve `Admision::igual_o_vieja` (también si está con `fallo`: así se recuerda).
3. `const Admision tope = topes_de_ficha(lista, ficha.publica);` (ya existe, archivo `lista_de_nodo_topes.cpp`: cuenta los topes por lista, cajón, IP, red y relay salteando la misma huella y las `fallo`). Si `tope != Admision::nueva`, devuelve `tope`. No contar esos topes de nuevo acá.
4. `sigue = existente está && su comprobacion == EstadoDeFicha::comprobada && misma dirección && ahora - su comprobada_en < lista.topes.espera_de_comprobacion`. «Misma dirección» (ayudante `static`): `directo` iguales (los dos vacíos, o los dos con `red::operator==` verdadero) y `relay` iguales (los dos vacíos, o los dos con la misma `huella` y el mismo `camino.tipo`, `camino.direccion` y `camino.nombre`).
5. `de = red_del_nodo(quien_la_paso)`. Si `!sigue` y las guardadas con `EstadoDeFicha::sin_comprobar` y `red_de_quien_la_paso == de` (un `std::count_if` sobre `lista.fichas` que saltea la de la misma `huella`) son `>= lista.topes.pendientes_por_red` → `Admision::tope_de_pendientes`.
6. Si `!es_ficha_firmada_valida(ficha, fecha)` → `Admision::invalida`.
7. Guarda en `lista.fichas[huella]` una `FichaDeNodo` con `ficha`, `comprobacion = sigue ? EstadoDeFicha::comprobada : EstadoDeFicha::sin_comprobar`, `red_de_quien_la_paso = de` y `comprobada_en = sigue ? (la comprobada_en de la existente) : InstanteDeNodo{}` (leer los datos de la existente antes de pisarla). Pone `lista.cambio[cajon] = true`. Devuelve `Admision::renovada` si existía, si no `Admision::nueva`.

## Reglas del área (docs/invariantes.md)

- **Con el relay en uso el servidor nunca es nodo:** la lista no toca la red; lo decide el servidor.
- **Lo que entra por libreta, cajón o enlace de entrada tiene que ser público:** toda ficha pasa `es_ficha_publica_aceptable` con `ReglasDeEnlace{}` (lo hace `es_ficha_firmada_valida`) antes de guardarse o pasarse.
- **En los cajones los topes cuentan por la dirección de la ficha** (o su relay), no por el nodo que la pasa.
- **Por cajón solo viaja una ficha comprobada:** una comprobada no se vuelve a comprobar antes de su renovación; una que falló no se pasa.
- **La ficha firmada se comprueba sola:** se guarda solo si `es_ficha_firmada_valida(ficha, fecha)` da verdadero.
- **El intercambio de nodo solo acepta lo pedido y no se queda quieto:** los topes y plazos usan `InstanteDeNodo`, nunca la fecha de la PC.
- **Las fichas sin comprobar no llenan la lista del nodo:** una con `fallo` no cuenta para el tope de 2.000 ni para los topes por IP, red o relay; se recuerdan como mucho 256. Las sin comprobar entran como mucho 256 por red (/24, /48) del nodo que las pasó. El tope por relay (32) se cuenta por huella y por camino del relay (IP por /64, o el nombre), sin el puerto.
- **Las comprobaciones por cajón tienen tope total y por red:** 1 por IP de destino cada 30 min, 8 por red de destino (/24, /48) cada 30 min y 20 por minuto en total.
- **Una renovación con la misma dirección sigue comprobada** hasta 30 min después de su última comprobación; con otra dirección vuelve a sin comprobar.

## Reglas de código

- Sin comentarios. Nada de `// namespace` al cerrar.
- Prohibido `memcpy`, `strcpy`, `sprintf`, `new` y `delete`: `std::vector`, `std::array`, `std::map`, algoritmos de `<algorithm>`.
- Solo funciones de Windows que existan en XP (acá no hace falta ninguna). No usar la hora del sistema adentro: `fecha` y `ahora` llegan como argumentos.
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX: `static_cast` en toda conversión que achique, nada de comparar con signo contra sin signo, nada de variables sin usar.
- Lo más corto posible: reusar lo de «Lo que se usa»; sin líneas vacías de más.

## Qué no hacer

- No tocar ningún otro archivo ni agregar funciones a la cabecera.
- No tocar ni leer `comprobado_por_ip`, `comprobado_por_red`, `comprobaciones` ni `resumen`: son de B2b y B3.
- Devolvé `src/common/protocol/lista_de_nodo.cpp` entero.
