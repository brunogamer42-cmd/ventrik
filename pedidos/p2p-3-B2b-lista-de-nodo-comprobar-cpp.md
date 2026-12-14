# Pedido p2p-3-B2b: `src/common/protocol/lista_de_nodo_comprobar.cpp` (archivo nuevo)

Lista de PC a PC, paso 3: la lista de fichas de un nodo pide la comprobación de alcance de las fichas sin comprobar a un `ComprobadorDeNodo` (una función que se le pasa; en las pruebas aprueba sin red, la de verdad es del paso 4), con topes para que nadie la use para martillar a un tercero: 1 por IP de destino cada 30 min, 8 por red de destino cada 30 min y 20 por minuto en total. Las que fallan se recuerdan (no se vuelven a comprobar hasta su renovación), como mucho 256. Sin red, sin hilos, sin reloj: `ahora` llega como argumento.

Archivo nuevo: `src/common/protocol/lista_de_nodo_comprobar.cpp`, en `namespace ventrik::protocolo`. Define SOLO `comprobar_fichas` (con sus ayudantes `static` o en namespace anónimo). Usa `destino_de` (ya escrita en `lista_de_nodo.cpp`, pedido p2p-3-B2): no la escribas. Empieza con `#include "common/protocol/lista_de_nodo.h"` y solo los `#include <...>` de la biblioteca estándar que use (por ejemplo `<algorithm>`). Tiene que entrar en 100 líneas. La cabecera (pedido p2p-3-B1) ya existe y es esta (dentro de `namespace ventrik::protocolo`):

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

- `destino_de(publica, false)` da la IP de destino de la ficha (IPv4 entera, IPv6 por /64, o el nombre del relay en minúscula) y `destino_de(publica, true)` su red (/24, /48, o el mismo nombre); escrita en `src/common/protocol/lista_de_nodo.cpp` (pedido p2p-3-B2).
- `src/common/protocol/ficha_firmada.h:19`: `struct FichaFirmada { cifrado::ClavePublica clave{}; std::uint64_t fecha = 0; FichaPublica publica; std::vector<std::uint8_t> firma; };` (`publica.huella` es la huella).

## Qué hace

**`comprobar_fichas(lista, comprobador, ahora)`** devuelve cuántas comprobó en esta llamada:
1. Si `!comprobador`, devuelve 0.
2. Limpia lo viejo (`espera = lista.topes.espera_de_comprobacion`): borra de `lista.comprobado_por_ip` cada entrada con `ahora - t >= espera`; en `lista.comprobado_por_red` saca de cada vector los instantes con `ahora - t >= espera` y borra la entrada si queda vacía; de `lista.comprobaciones` saca del frente mientras `ahora - front() >= std::chrono::seconds(60)`.
3. Recorre `lista.fichas` en orden; solo las de `EstadoDeFicha::sin_comprobar` (las `comprobada` y las `fallo` nunca se vuelven a comprobar acá):
   - si `lista.comprobaciones.size() >= lista.topes.comprobaciones_por_minuto`, corta el recorrido;
   - `ip = destino_de(f.ficha.publica, false)`, `red = destino_de(f.ficha.publica, true)`;
   - si `ip` está en `lista.comprobado_por_ip`, la saltea (espera su turno);
   - si `lista.comprobado_por_red` tiene `red` con `size() >= lista.topes.comprobaciones_por_red`, la saltea;
   - anota: `lista.comprobado_por_ip[ip] = ahora`, `lista.comprobado_por_red[red].push_back(ahora)`, `lista.comprobaciones.push_back(ahora)`;
   - `f.comprobacion = comprobador(f.ficha) ? EstadoDeFicha::comprobada : EstadoDeFicha::fallo`, `f.comprobada_en = ahora`, `lista.cambio[f.ficha.publica.huella[0] >> 2] = true`, y suma 1 a la cuenta.
4. Al final, mientras las de `EstadoDeFicha::fallo` sean más que `lista.topes.fallos_recordados`, borra de `lista.fichas` la de `fallo` con la `comprobada_en` más vieja (si empatan, la primera del mapa).
5. Devuelve la cuenta.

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
- No tocar `resumen` ni llamar funciones de B3.
- Devolvé `src/common/protocol/lista_de_nodo_comprobar.cpp` entero.
