# Pedido p2p-3-B3: `src/common/protocol/lista_de_nodo_cajones.cpp` (archivo nuevo)

Lista de PC a PC, paso 3: los 64 cajones de la lista de un nodo. Cajón = `huella[0] >> 2`. Dos nodos comparan un resumen de 8 bytes por cajón; donde difieren, se mandan el índice del cajón (huella y fecha de cada ficha) y se piden solo lo que les falta o tienen más viejo. Por cajón solo viajan las fichas `comprobada`: nunca las `sin_comprobar` ni las `fallo`. Sin red, sin hilos, sin reloj.

Archivo nuevo: `src/common/protocol/lista_de_nodo_cajones.cpp`, en `namespace ventrik::protocolo`. Define SOLO `cajon_de`, `resumenes`, `cajones_distintos`, `indice_de_cajon`, `que_me_falta` y `fichas_pedidas` (con ayudantes `static` o en namespace anónimo). `vencer_fichas` ya está escrita en `lista_de_nodo.cpp` (pedido p2p-3-B2): se llama, no se escribe. Empieza con `#include "common/protocol/lista_de_nodo.h"`, después `#include "common/cifrado/clave.h"`, y solo los `#include <...>` de la biblioteca estándar que use. Tiene que entrar en 120 líneas. La cabecera (pedido p2p-3-B1) ya existe y es esta (dentro de `namespace ventrik::protocolo`):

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

- `src/common/cifrado/clave.h:21` `using Resumen = std::array<std::uint8_t, 32>;` y `:46` `std::optional<Resumen> resumir(gsl::span<const std::uint8_t> datos);` (namespace `ventrik::cifrado`; se llama con `gsl::span<const std::uint8_t>(bytes.data(), bytes.size())`).
- `vencer_fichas(lista, fecha)` (pedido p2p-3-B2): borra las vencidas y marca su cajón en `lista.cambio`.
- `src/common/cifrado/huella.h:18`: `using Bytes = std::array<std::uint8_t, 32>;` (se compara con `==` y `<`; `lista.fichas` es un `std::map` ordenado por huella).
- `src/common/protocol/ficha_firmada.h:19`: `struct FichaFirmada { cifrado::ClavePublica clave{}; std::uint64_t fecha = 0; FichaPublica publica; std::vector<std::uint8_t> firma; };` (`publica.huella` es la huella).

## Qué hace cada función

**`cajon_de(huella)`**: devuelve `huella[0] >> 2` (de 0 a 63).

**`resumenes(lista, fecha)`**: primero `vencer_fichas(lista, fecha)`. Después, para cada cajón `c` de 0 a `kCajonesDeNodo - 1` con `lista.cambio[c]`: arma un `std::vector<std::uint8_t>` con, por cada ficha `comprobada` del cajón en orden de huella (las del mapa desde `lower_bound` de la huella con primer byte `c * 4` y el resto en cero, mientras `cajon_de` dé `c`), sus 32 bytes de huella y después su `ficha.fecha` en 8 bytes little-endian (byte `i` = `static_cast<std::uint8_t>(fecha >> (8 * i))`). Si el vector queda vacío, `lista.resumen[c] = 0`; si no, `r = cifrado::resumir(...)` y `lista.resumen[c]` = los primeros 8 bytes de `*r` leídos en little-endian (`r[i]` va a `<< (8 * i)`), o 0 si `r` no tiene valor. Pone `lista.cambio[c] = false`. Devuelve `lista.resumen`.

**`cajones_distintos(mios, suyos)`**: máscara de 64 bits con el bit `c` (`std::uint64_t{1} << c`) prendido donde `mios[c] != suyos[c]`.

**`indice_de_cajon(lista, cajon)`**: si `cajon >= kCajonesDeNodo`, vector vacío. Si no, un `HuellaYFecha{huella, ficha.fecha}` por cada ficha `comprobada` del cajón, en orden de huella.

**`que_me_falta(lista, indice)`**: para cada entrada del índice del otro, en su orden: agrega su huella si no está en `lista.fichas`, o si la guardada tiene `ficha.fecha` menor que la del índice. Si la tengo con fecha igual o más nueva (en cualquier estado, también `sin_comprobar` o `fallo`), no la pido.

**`fichas_pedidas(lista, huellas)`**: para cada huella pedida, en su orden: si está en `lista.fichas` y es `comprobada`, agrega su `ficha`. Las que no están o no son `comprobada` se saltean (nunca se manda una ficha que nadie pidió ni una sin comprobar).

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
- No tocar `comprobado_por_ip`, `comprobado_por_red` ni `comprobaciones`, ni cambiar el estado de ninguna ficha.
- Devolvé `src/common/protocol/lista_de_nodo_cajones.cpp` entero.
