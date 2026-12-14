# Pedido p2p-3-C3: `src/common/protocol/intercambio_nodo_lados.cpp` (archivo nuevo)

Lista de PC a PC, paso 3: el servidor como nodo. El arranque de cada lado del intercambio entre dos nodos (quien llama manda el 126; quien atiende lo compara y contesta el 127), los plazos (60 s en total, 10 s sin recibir ningún marco) y el tope de bytes mandados. Máquina de estados SIN sockets, sin hilos y sin reloj propio: `fecha` (segundos de la PC) sirve solo para las fichas y para comparar relojes; los plazos usan `InstanteDeNodo` (reloj monótono), nunca la fecha.

Archivo nuevo: `src/common/protocol/intercambio_nodo_lados.cpp`, en `namespace ventrik::protocolo`. Define SOLO estas seis funciones miembro de `IntercambioDeNodo`: `empezar_llamando`, `empezar_atendiendo`, `revisar_plazos`, `cortar`, `mandar` y `fichas_comprobadas`. Las demás (`recibir`, `mandar_indice`, `seguir`, `al_recibir_*`) van en otro archivo (pedido p2p-3-C2): no escribirlas ni llamarlas. Empieza con `#include "common/protocol/intercambio_nodo.h"` y después solo los `#include <...>` de la biblioteca estándar que use (por ejemplo `<algorithm>`, `<utility>`). Tiene que entrar en 90 líneas.

La cabecera (pedido p2p-3-C1) ya existe; esto es lo que importa (dentro de `namespace ventrik::protocolo`):

```cpp
constexpr std::uint64_t kRelojDeNodo = 7200;

struct TopesDeIntercambio {
  std::chrono::seconds total{60};
  std::chrono::seconds quieto{10};
  std::size_t recibidos = 1048576;
  std::size_t mandados = 1048576;
};

struct MarcoDeNodo {
  TipoMensaje tipo = TipoMensaje::nodo_listo;
  std::vector<std::uint8_t> cuerpo;
};

enum class CorteDeNodo : std::uint8_t {
  ninguno,
  protocolo,
  reloj,
  mal_hecho,
  fuera_de_orden,
  no_pedido,
  bytes,
  tiempo,
  quieto
};

inline bool reloj_de_nodo_cerca(std::uint64_t suyo, std::uint64_t mio) {
  return (suyo > mio ? suyo - mio : mio - suyo) <= kRelojDeNodo;
}

class IntercambioDeNodo {
 public:
  IntercambioDeNodo(ListaDeNodo& lista, const red::Direccion& quien, TopesDeIntercambio topes = {})
      : lista_(&lista), quien_(quien), topes_(topes) {}

  std::vector<MarcoDeNodo> empezar_llamando(std::uint64_t fecha, InstanteDeNodo ahora);
  std::vector<MarcoDeNodo> empezar_atendiendo(const NodoHola& hola, std::uint64_t fecha, InstanteDeNodo ahora);
  std::vector<MarcoDeNodo> recibir(TipoMensaje tipo, gsl::span<const std::uint8_t> cuerpo, std::uint64_t fecha,
                                   InstanteDeNodo ahora);
  bool revisar_plazos(InstanteDeNodo ahora);

  bool terminado() const { return corte_ == CorteDeNodo::ninguno && yo_listo_ && otro_listo_; }
  bool cortado() const { return corte_ != CorteDeNodo::ninguno; }
  CorteDeNodo corte() const { return corte_; }
  std::size_t bytes_recibidos() const { return recibidos_; }
  std::size_t bytes_mandados() const { return mandados_; }

 private:
  void cortar(CorteDeNodo motivo);
  void mandar(std::vector<MarcoDeNodo>& salida, TipoMensaje tipo, Escritor escritor);
  std::uint16_t fichas_comprobadas() const;
  void mandar_indice(std::size_t cajon, std::vector<MarcoDeNodo>& salida);
  void seguir(std::vector<MarcoDeNodo>& salida);
  void al_recibir_cajones(Lector& lector, std::uint64_t fecha, std::vector<MarcoDeNodo>& salida);
  void al_recibir_indice(Lector& lector, std::vector<MarcoDeNodo>& salida);
  void al_recibir_pedido(Lector& lector, std::vector<MarcoDeNodo>& salida);
  void al_recibir_fichas(Lector& lector, std::uint64_t fecha, InstanteDeNodo ahora, std::vector<MarcoDeNodo>& salida);
  void al_recibir_listo(Lector& lector);

  ListaDeNodo* lista_;
  red::Direccion quien_;
  TopesDeIntercambio topes_;
  bool empezado_ = false;
  bool llamando_ = false;
  bool con_cajones_ = false;
  bool yo_listo_ = false;
  bool otro_listo_ = false;
  std::uint64_t mascara_ = 0;
  std::uint64_t indices_recibidos_ = 0;
  std::set<cifrado::Huella::Bytes> mandadas_;
  std::vector<cifrado::Huella::Bytes> por_pedir_;
  std::vector<cifrado::Huella::Bytes> en_vuelo_;
  CorteDeNodo corte_ = CorteDeNodo::ninguno;
  InstanteDeNodo inicio_{};
  InstanteDeNodo ultimo_{};
  std::size_t recibidos_ = 0;
  std::size_t mandados_ = 0;
};
```

## Lo que se usa (ya existe; no escribir nada de esto)

- `src/common/protocol/nodo_mensajes.h` (namespace `ventrik::protocolo`): `kProtocoloDeNodo` (`std::uint16_t`, vale 1); `struct NodoHola { std::uint16_t protocolo_minimo; std::uint16_t protocolo_maximo; std::uint64_t ahora; std::uint16_t fichas; std::array<std::uint64_t, 64> resumenes; };` (valores por defecto: protocolos en `kProtocoloDeNodo`, el resto en 0); `struct NodoCajones { std::uint16_t protocolo = kProtocoloDeNodo; std::uint64_t ahora = 0; std::uint16_t fichas = 0; std::uint64_t mascara = 0; };`; `void escribir(Escritor&, const NodoHola&);` y `void escribir(Escritor&, const NodoCajones&);`.
- `src/common/protocol/lista_de_nodo.h`: `using ResumenesDeNodo = std::array<std::uint64_t, 64>;`; `ListaDeNodo` tiene `std::map<cifrado::Huella::Bytes, FichaDeNodo> fichas;`, y `FichaDeNodo` tiene `EstadoDeFicha comprobacion` (`enum class EstadoDeFicha : std::uint8_t { sin_comprobar, comprobada, fallo };`); `ResumenesDeNodo resumenes(ListaDeNodo& lista, std::uint64_t fecha);` (vence las fichas y devuelve los 64 resúmenes) y `std::uint64_t cajones_distintos(const ResumenesDeNodo& mios, const ResumenesDeNodo& suyos);` (máscara de los cajones distintos).
- `src/common/protocol/bytes.h`: `class Escritor` con `Escritor() = default;`, `bool ok() const;` y `std::vector<std::uint8_t> soltar() &&;`.
- `src/common/protocol/mensajes.h`: `TipoMensaje::nodo_hola` (126) y `TipoMensaje::nodo_cajones` (127).

## Qué hace cada función

**`cortar(motivo)`**: si `corte_ == CorteDeNodo::ninguno`, `corte_ = motivo` (queda el primer motivo; uno nuevo no lo pisa).

**`mandar(salida, tipo, escritor)`**: si `cortado()`, no hace nada. Si `!escritor.ok()`: `cortar(CorteDeNodo::mal_hecho)`, `salida.clear()` y nada más. Si no, `auto cuerpo = std::move(escritor).soltar();`; si `cuerpo.size() > topes_.mandados - mandados_` (sin pasarse: `mandados_` nunca supera `topes_.mandados`): `cortar(CorteDeNodo::bytes)`, `salida.clear()`, sin sumar nada. Si entra: `mandados_ += cuerpo.size()` y agrega `MarcoDeNodo{tipo, std::move(cuerpo)}` al final de `salida`.

**`fichas_comprobadas()`**: cuántas fichas de `lista_->fichas` tienen `comprobacion == EstadoDeFicha::comprobada`, como mucho 65535, con `static_cast<std::uint16_t>`.

**`empezar_llamando(fecha, ahora)`**:
1. Si `empezado_`: `cortar(CorteDeNodo::fuera_de_orden)` y devuelve vacío.
2. `empezado_ = true; llamando_ = true; inicio_ = ahora; ultimo_ = ahora;`
3. Arma `NodoHola hola;` con `hola.resumenes = resumenes(*lista_, fecha);` (primero, porque vence fichas), después `hola.ahora = fecha;` y `hola.fichas = fichas_comprobadas();`.
4. `Escritor escritor; escribir(escritor, hola);` y `mandar(salida, TipoMensaje::nodo_hola, std::move(escritor));`. Devuelve `salida` (un marco de 526 bytes, o vacío si se cortó).

**`empezar_atendiendo(hola, fecha, ahora)`**:
1. Si `empezado_`: `cortar(CorteDeNodo::fuera_de_orden)` y devuelve vacío.
2. `empezado_ = true; llamando_ = false; inicio_ = ahora; ultimo_ = ahora;`
3. Si `hola.protocolo_minimo > kProtocoloDeNodo || hola.protocolo_maximo < kProtocoloDeNodo`: `cortar(CorteDeNodo::protocolo)` y devuelve vacío.
4. Si `!reloj_de_nodo_cerca(hola.ahora, fecha)`: `cortar(CorteDeNodo::reloj)` y devuelve vacío (a más de 7.200 s no se contesta nada).
5. `mascara_ = cajones_distintos(resumenes(*lista_, fecha), hola.resumenes);` y `con_cajones_ = true;`.
6. Arma `NodoCajones cajones;` con `ahora = fecha`, `fichas = fichas_comprobadas()`, `mascara = mascara_` (y `protocolo` en su valor por defecto); lo escribe y `mandar(salida, TipoMensaje::nodo_cajones, std::move(escritor));` (20 bytes).
7. Si `mascara_ == 0` y no se cortó: `yo_listo_ = true; otro_listo_ = true;` (nada que pasar: terminado).
8. Devuelve `salida`.

**`revisar_plazos(ahora)`**: si `!empezado_` o `terminado()`, devuelve `cortado()` sin cambiar nada. Si no está cortado: si `ahora - inicio_ >= topes_.total`, `cortar(CorteDeNodo::tiempo)`; si no, si `ahora - ultimo_ >= topes_.quieto`, `cortar(CorteDeNodo::quieto)`. Devuelve `cortado()`. (Comparar duraciones de `std::chrono` directo: `ahora - inicio_` contra `topes_.total`.)

## Reglas del área (docs/invariantes.md)

- **El intercambio de nodo solo acepta lo pedido y no se queda quieto:** un 130 con una ficha que nadie pidió, un 128 de un cajón fuera de la máscara o repetido, o un 129 de algo que no se mandó cortan el intercambio. Los dos lados cortan si el reloj del otro (126 o 127) está a más de 7.200 s. Un intercambio sin ningún marco en 10 s se corta, y a los 60 s siempre. Todo lo que manda el nodo cuenta para la subida total por minuto (la lleva el servidor, paso D); sin lugar, se corta. Los topes y plazos usan `InstanteDeNodo`, nunca la fecha de la PC.
- **Con el relay en uso el servidor nunca es nodo:** lo decide `puede_ser_nodo` en el servidor; este archivo no toca la red.
- **Las fichas sin comprobar no llenan la lista del nodo**, **Las comprobaciones por cajón tienen tope total y por red** y **Una renovación con la misma dirección sigue comprobada:** son de la lista; este archivo no cambia el estado de ninguna ficha ni llama a `comprobar_fichas`.
- Protocolo: todo cuerpo se escribe con el `Escritor` (little-endian, tamaño fijo); nunca un struct tal como está en memoria.

## Reglas de código

- Sin comentarios. Nada de `// namespace` al cerrar.
- Prohibido `memcpy`, `strcpy`, `sprintf`, `new`, `delete` y `reinterpret_cast`.
- No usar la hora del sistema adentro: `fecha` y `ahora` llegan como argumentos.
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX: `static_cast` en toda conversión que achique, nada de comparar con signo contra sin signo, nada de variables ni parámetros sin usar.
- Lo más corto posible; sin líneas vacías de más.

## Qué no hacer

- No tocar ningún otro archivo ni agregar funciones a la cabecera.
- No escribir `recibir`, `mandar_indice`, `seguir` ni ninguna `al_recibir_*` (son del pedido p2p-3-C2).
- No tocar `mandadas_`, `por_pedir_`, `en_vuelo_`, `indices_recibidos_` ni `recibidos_`.
- Devolvé `src/common/protocol/intercambio_nodo_lados.cpp` entero.
