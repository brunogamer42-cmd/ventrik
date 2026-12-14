# Pedido p2p-3-C2: `src/common/protocol/intercambio_nodo.cpp` (archivo nuevo)

Lista de PC a PC, paso 3: el servidor como nodo. Lo que hace cada lado del intercambio entre dos nodos al recibir los mensajes 127 a 131: orden, validación de lo pedido y respuesta. Máquina de estados SIN sockets, sin hilos y sin reloj propio: `fecha` (segundos de la PC) sirve solo para las fichas y para comparar relojes; los plazos usan `InstanteDeNodo`. Los datos vienen de otra PC: todo cuerpo pasa por el `Lector` y por las funciones `leer` ya escritas, que validan cada longitud.

**Ida y vuelta:** A (quien llama) manda 126 → B (quien atiende) compara y manda 127 con la máscara de cajones distintos (esa parte ya está escrita, pedido p2p-3-C3) → A manda el 128 de cada cajón de la máscara → B contesta con su 128 de ese cajón recién al recibir el de A → cada lado pide (129, de a 8, uno en vuelo) lo que le falta o tiene más viejo y recibe 130 → cada lado manda 131 cuando ya no pide nada. Con los dos listos, terminado. Los dos lados se piden: un nodo vacío baja todo y nunca le borra nada al otro.

Archivo nuevo: `src/common/protocol/intercambio_nodo.cpp`, en `namespace ventrik::protocolo`. Define SOLO estas funciones miembro de `IntercambioDeNodo`: `recibir`, `mandar_indice`, `seguir` y `al_recibir_cajones`. Las otras (`al_recibir_indice`, `al_recibir_pedido`, `al_recibir_fichas` y `al_recibir_listo` en `intercambio_nodo_recibir.cpp`, pedido p2p-3-C2b, ya escritas; `empezar_llamando`, `empezar_atendiendo`, `revisar_plazos`, `cortar`, `mandar` y `fichas_comprobadas` en `intercambio_nodo_lados.cpp`) están en otros archivos: se llaman, no se escriben. Empieza con `#include "common/protocol/intercambio_nodo.h"` y después solo los `#include <...>` de la biblioteca estándar que use (por ejemplo `<algorithm>`). Tiene que entrar en 100 líneas.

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

- Escritas en p2p-3-C3 (miembros de `IntercambioDeNodo`): `cortar(motivo)` (guarda el primer motivo; después `cortado()` da verdadero); `mandar(salida, tipo, escritor)` (si el escritor falló o el cuerpo no entra en `topes_.mandados`, corta y vacía `salida`; si no, suma los bytes y agrega el marco; cortado, no hace nada); `revisar_plazos(ahora)` (corta con `tiempo` a los 60 s desde el inicio o con `quieto` a los 10 s desde `ultimo_`, y devuelve `cortado()`). `empezar_atendiendo` ya deja, del lado que atiende, `con_cajones_ = true` y `mascara_` puestos.
- `src/common/protocol/nodo_mensajes.h` (namespace `ventrik::protocolo`): `kProtocoloDeNodo` (1), `kCajonesDeNodo` (64), `kMaximoFichasPorPedido` (8), `kMaximoCuerpoNodo` (40960); `struct NodoCajones { std::uint16_t protocolo; std::uint64_t ahora; std::uint16_t fichas; std::uint64_t mascara; };`, `struct EntradaDeIndiceDeNodo { cifrado::Huella::Bytes huella{}; std::uint64_t fecha = 0; };`, `struct NodoIndice { std::uint8_t cajon = 0; std::vector<EntradaDeIndiceDeNodo> entradas; };`, `struct NodoPedirFichas { std::vector<cifrado::Huella::Bytes> huellas; };`, `struct NodoFichas { std::vector<FichaFirmada> fichas; };`, `struct NodoListo {};`, y `void escribir(Escritor&, const X&);` / `void leer(Lector&, X&);` de cada uno. Cada `leer` deja el `Lector` con error (`!lector.ok()`) si el cuerpo está mal hecho o sobran bytes; el de `NodoIndice` ya garantiza `cajon < 64`, como mucho 128 entradas, en orden y todas de ese cajón; el de `NodoPedirFichas`, de 1 a 8 huellas; el de `NodoFichas`, como mucho 8.
- `src/common/protocol/lista_de_nodo.h`: `struct HuellaYFecha { cifrado::Huella::Bytes huella{}; std::uint64_t fecha = 0; };`; `std::vector<HuellaYFecha> indice_de_cajon(const ListaDeNodo& lista, std::size_t cajon);` (solo las comprobadas, en orden); `std::vector<cifrado::Huella::Bytes> que_me_falta(const ListaDeNodo& lista, const std::vector<HuellaYFecha>& indice);`; `std::vector<FichaFirmada> fichas_pedidas(const ListaDeNodo& lista, const std::vector<cifrado::Huella::Bytes>& huellas);` (solo las comprobadas); `Admision admitir_ficha(ListaDeNodo& lista, const FichaFirmada& ficha, const red::Direccion& quien_la_paso, std::uint64_t fecha, InstanteDeNodo ahora);` (verifica la firma y los topes; la ficha entra sin comprobar).
- `src/common/protocol/ficha_firmada.h:19`: `struct FichaFirmada { ...; FichaPublica publica; ... };` y la huella de la ficha es `ficha.publica.huella` (`cifrado::Huella::Bytes`).
- `src/common/protocol/bytes.h`: `explicit Lector(gsl::span<const std::uint8_t> datos);`, `bool ok() const;`; `Escritor() = default;`.

## Qué hace cada función

En todas: apenas algo corta, `return` (no seguir procesando).

**`recibir(tipo, cuerpo, fecha, ahora)`**:
1. Si `!empezado_`: `cortar(CorteDeNodo::fuera_de_orden)` y devuelve vacío.
2. Si `cortado()` o `terminado()`: devuelve vacío sin cambiar nada.
3. Si `revisar_plazos(ahora)`: devuelve vacío.
4. `ultimo_ = ahora;`. Si `cuerpo.size() > topes_.recibidos - recibidos_`: `cortar(CorteDeNodo::bytes)` y devuelve vacío. Si no, `recibidos_ += cuerpo.size();`.
5. Si `cuerpo.size() > kMaximoCuerpoNodo`: `cortar(CorteDeNodo::mal_hecho)` y devuelve vacío.
6. `Lector lector(cuerpo); std::vector<MarcoDeNodo> salida;` y según `tipo`: `nodo_cajones` → `al_recibir_cajones(lector, fecha, salida)`; `nodo_indice` → `al_recibir_indice(lector, salida)`; `nodo_pedir_fichas` → `al_recibir_pedido(lector, salida)`; `nodo_fichas` → `al_recibir_fichas(lector, fecha, ahora, salida)`; `nodo_listo` → `al_recibir_listo(lector)`; cualquier otro (también `nodo_hola`) → `cortar(CorteDeNodo::fuera_de_orden)`.
7. Si `cortado()`, devuelve vacío; si no, `salida`.

**`mandar_indice(cajon, salida)`**: `NodoIndice indice;` con `indice.cajon = static_cast<std::uint8_t>(cajon)`; por cada `HuellaYFecha` de `indice_de_cajon(*lista_, cajon)`, en su orden: agrega `EntradaDeIndiceDeNodo{huella, fecha}` a `indice.entradas` y `mandadas_.insert(huella)` (solo lo que se mandó en un 128 se puede pedir). Lo escribe y `mandar(salida, TipoMensaje::nodo_indice, std::move(escritor))`.

**`seguir(salida)`**: si `cortado()` o `!en_vuelo_.empty()`, nada (uno en vuelo por lado). Si `!por_pedir_.empty()`: pasa las primeras `std::min(kMaximoFichasPorPedido, por_pedir_.size())` huellas de `por_pedir_` a `en_vuelo_` (sacándolas de `por_pedir_`), arma `NodoPedirFichas` con `en_vuelo_`, lo escribe y `mandar(salida, TipoMensaje::nodo_pedir_fichas, ...)`. Si no, y `!yo_listo_ && indices_recibidos_ == mascara_`: `yo_listo_ = true;` y manda `NodoListo{}` con `TipoMensaje::nodo_listo`.

**`al_recibir_cajones(lector, fecha, salida)`** (127, solo le llega a quien llamó):
1. Si `!llamando_ || con_cajones_`: `cortar(CorteDeNodo::fuera_de_orden)`.
2. `NodoCajones cajones; leer(lector, cajones);` si `!lector.ok()`: `cortar(CorteDeNodo::mal_hecho)`.
3. Si `cajones.protocolo != kProtocoloDeNodo`: `cortar(CorteDeNodo::protocolo)`. Si `!reloj_de_nodo_cerca(cajones.ahora, fecha)`: `cortar(CorteDeNodo::reloj)`.
4. `con_cajones_ = true; mascara_ = cajones.mascara;`. Si `mascara_ == 0`: `yo_listo_ = true; otro_listo_ = true;` y nada más (terminado).
5. Para cada cajón `c` de 0 a `kCajonesDeNodo - 1`, en orden, con el bit `(std::uint64_t{1} << c)` prendido en `mascara_`: `mandar_indice(c, salida)`. (Acá no se llama a `seguir`.)

## Reglas del área (docs/invariantes.md)

- **El intercambio de nodo solo acepta lo pedido y no se queda quieto:** un 130 con una ficha que nadie pidió, un 128 de un cajón fuera de la máscara o repetido, o un 129 de algo que no se mandó cortan el intercambio. Los dos lados cortan si el reloj del otro (126 o 127) está a más de 7.200 s. Un intercambio sin ningún marco en 10 s se corta, y a los 60 s siempre. Todo lo que manda el nodo cuenta para la subida total por minuto (la lleva el servidor, paso D); sin lugar, se corta. Los topes y plazos usan `InstanteDeNodo`, nunca la fecha de la PC.
- **Con el relay en uso el servidor nunca es nodo:** lo decide `puede_ser_nodo` en el servidor; este archivo no toca la red.
- **Las fichas sin comprobar no llenan la lista del nodo**, **Las comprobaciones por cajón tienen tope total y por red** y **Una renovación con la misma dirección sigue comprobada:** son de la lista: toda ficha recibida entra solo por `admitir_ficha` (que verifica la firma y los topes y la deja sin comprobar); este archivo no cambia el estado de ninguna ficha ni llama a `comprobar_fichas`. Por cajón solo viajan comprobadas: lo garantizan `indice_de_cajon` y `fichas_pedidas`.
- **La ficha firmada se comprueba sola:** una ficha del 130 se guarda solo si `es_ficha_firmada_valida` da verdadero; eso lo hace `admitir_ficha`, no este archivo.
- Protocolo: todo mensaje de red pasa por el `Lector` y su `leer`, que valida cada longitud antes de copiar; nunca un struct tal como está en memoria.

## Reglas de código

- Sin comentarios. Nada de `// namespace` al cerrar.
- Prohibido `memcpy`, `strcpy`, `sprintf`, `new`, `delete` y `reinterpret_cast`: `std::vector`, `std::set`, `std::find`, `std::copy`.
- No usar la hora del sistema adentro: `fecha` y `ahora` llegan como argumentos.
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX: `static_cast` en toda conversión que achique, nada de comparar con signo contra sin signo, nada de variables ni parámetros sin usar.
- Lo más corto posible; sin líneas vacías de más.

## Qué no hacer

- No tocar ningún otro archivo ni agregar funciones a la cabecera.
- No escribir `al_recibir_indice`, `al_recibir_pedido`, `al_recibir_fichas` ni `al_recibir_listo` (pedido p2p-3-C2b).
- No escribir `empezar_llamando`, `empezar_atendiendo`, `revisar_plazos`, `cortar`, `mandar` ni `fichas_comprobadas` (son del pedido p2p-3-C3).
- No cambiar `lista_->fichas` más que con `admitir_ficha`; nunca borrar una ficha.
- Devolvé `src/common/protocol/intercambio_nodo.cpp` entero.
