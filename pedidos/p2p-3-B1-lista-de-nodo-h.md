# Pedido p2p-3-B1: `src/common/protocol/lista_de_nodo.h` (archivo nuevo)

Lista de PC a PC, paso 3: la lista de fichas de un nodo, en memoria y sin base. Las fichas firmadas se guardan por huella en 64 cajones (cajón = `huella[0] >> 2`); cada ficha queda `sin_comprobar`, `comprobada` o `fallo`, y por cajón solo viajan las comprobadas. Sin red, sin hilos, sin archivos y sin reloj propio: la fecha de la PC (segundos) entra como `std::uint64_t fecha` y sirve solo para las fechas de las fichas; los topes y plazos usan `InstanteDeNodo` (reloj monótono), nunca la fecha.

**Depende de p2p-3-A1** (`src/common/protocol/nodo_mensajes.h`, que define `kCajonesDeNodo` = 64 y `kMaximoFichasPorCajon` = 128): este pedido se corre recién cuando A1 está promovido.

Archivo nuevo: `src/common/protocol/lista_de_nodo.h`. Es exactamente esto (sin comentarios):

```cpp
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include "common/cifrado/huella.h"
#include "common/protocol/ficha_firmada.h"
#include "common/protocol/nodo_mensajes.h"
#include "common/red/red.h"

namespace ventrik::protocolo {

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

}
```

Lo que usa, tal como está en el proyecto:

- `src/common/cifrado/huella.h:18`: `using Bytes = std::array<std::uint8_t, 32>;` dentro de `class Huella` (`namespace ventrik::cifrado`).
- `src/common/red/red.h:23` `struct Direccion` y `:31` `using ClaveDeIp = std::array<std::uint8_t, 16>;` (`namespace ventrik::red`).
- `src/common/protocol/ficha_firmada.h:19` `struct FichaFirmada { cifrado::ClavePublica clave; std::uint64_t fecha; FichaPublica publica; std::vector<std::uint8_t> firma; };` (incluye `directorio_fichas.h`, donde está `FichaPublica`, línea 26).
- `src/common/protocol/nodo_mensajes.h` (pedido p2p-3-A1): `kCajonesDeNodo` y `kMaximoFichasPorCajon`.

Solo las declaraciones: los cuerpos los escriben p2p-3-B2 (`lista_de_nodo.cpp`: `destino_de`, `admitir_ficha`, `vencer_fichas`), p2p-3-B2b (`lista_de_nodo_comprobar.cpp`: `comprobar_fichas`) y p2p-3-B3 (`lista_de_nodo_cajones.cpp`: `cajon_de`, `resumenes`, `cajones_distintos`, `indice_de_cajon`, `que_me_falta`, `fichas_pedidas`).

## Reglas del área (docs/invariantes.md)

- **Con el relay en uso el servidor nunca es nodo:** la lista no se guarda ni se pasa con el relay en uso (lo decide el servidor; la lista no sabe de red).
- **Lo que entra por libreta, cajón o enlace de entrada tiene que ser público:** toda ficha pasa `es_ficha_publica_aceptable` con `ReglasDeEnlace{}` (dentro de `es_ficha_firmada_valida`).
- **En los cajones los topes cuentan por la dirección de la ficha** (o su relay), no por el nodo que la pasa.
- **Por cajón solo viaja una ficha comprobada:** una que falló no se pasa ni se vuelve a comprobar hasta su renovación.
- **La ficha firmada se comprueba sola:** se guarda solo si `es_ficha_firmada_valida` da verdadero.
- **El intercambio de nodo solo acepta lo pedido y no se queda quieto:** los topes y plazos usan `InstanteDeNodo`, nunca la fecha de la PC.
- **Las fichas sin comprobar no llenan la lista del nodo:** las de `fallo` no cuentan para los topes y se recuerdan como mucho 256; las sin comprobar, 256 por red del nodo que las pasó; el tope por relay (32) cuenta por huella y por camino del relay, sin el puerto.
- **Las comprobaciones por cajón tienen tope total y por red:** 1 por IP de destino y 8 por red de destino cada 30 min, 20 por minuto en total.
- **Una renovación con la misma dirección sigue comprobada** hasta 30 min después de su última comprobación.

## Qué no hacer

- Nada de comentarios, ninguna otra cosa en el archivo, nada de `// namespace` al cerrar.
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX.
- Devolvé `src/common/protocol/lista_de_nodo.h` entero.
