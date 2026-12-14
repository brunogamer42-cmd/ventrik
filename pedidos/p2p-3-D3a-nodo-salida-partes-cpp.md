# Pedido p2p-3-D3a: `src/server/nodo_salida_partes.cpp` (archivo nuevo)

Lista de PC a PC, paso 3: el servidor como nodo. La salida: cada `opciones_.cada` (300 s; en pruebas, ms), si el servidor puede ser nodo y no hay otra salida en curso, llama al siguiente de la rueda (primero las puertas fijas, después los activos de la libreta), cifra con TLS exigiendo la huella esperada y hace un intercambio como quien llama. Si el otro contestó, se anota en la libreta con la dirección a la que uno se conectó; si no, se le anota un fallo. Todo sin esperar: conectar, cifrar y leer no bloquean; el servidor pone el socket de la salida en su `select` y llama a `atender` en cada vuelta de red. También vence las fichas, pide las comprobaciones y, al dejar de ser nodo, corta todo y vacía la lista.

Archivo nuevo: `src/server/nodo_salida_partes.cpp`, en `namespace ventrik::servidor`. Define SOLO estas funciones de `NodoDelServidor`: `atender`, `socket_de_salida`, `salida_quiere_escribir`, `mandar_salida`, `terminar_salida` y `vaciar`. Ya escritas o en otro pedido (se llaman, no se escriben): el constructor, `atender_hola`, `recibir`, `sigue`, `soltar`, `subir` y `armar` (pedidos p2p-3-D2a y D2); `seguir_salida` (pedido p2p-3-D3, en `nodo_salida.cpp`). `siguiente_de_la_rueda`, `al_terminar_salida` y `fecha_de_nodo` son `inline` en la cabecera. Empieza con `#include "server/nodo_del_servidor.h"` y después solo los `#include <...>` de la biblioteca estándar que use (`<chrono>`, `<memory>`, `<utility>`, `<vector>`). Tiene que entrar en 95 líneas. La prueba de este pedido solo compila: seguí al pie de la letra lo de abajo.

La cabecera (pedido p2p-3-D1) ya existe; esto es lo que importa (dentro de `namespace ventrik::servidor`):

```cpp
struct OpcionesDeNodo {
  std::vector<protocolo::RelayConocido> puertas;
  std::chrono::milliseconds cada{300000};
  ...
  protocolo::TopesDeIntercambio intercambio;
  protocolo::ComprobadorDeNodo comprobador;
};

struct SalidaElegida {
  cifrado::Huella::Bytes huella{};
  red::Direccion direccion;
};

std::optional<SalidaElegida> siguiente_de_la_rueda(const std::vector<protocolo::RelayConocido>& puertas,
                                                   const protocolo::LibretaDeNodos& libreta, std::size_t& rueda);
void al_terminar_salida(protocolo::LibretaDeNodos& libreta, const SalidaElegida& salida, bool contesto,
                        std::uint64_t fecha);

class NodoDelServidor {
 public:
  void atender(bool es_nodo, std::uint64_t fecha, Instante ahora);
  const red::Socket* socket_de_salida() const;
  bool salida_quiere_escribir() const;
  ...
 private:
  bool armar(const std::vector<protocolo::MarcoDeNodo>& marcos, Instante ahora, std::vector<std::uint8_t>& salida);
  bool mandar_salida(const std::vector<protocolo::MarcoDeNodo>& marcos, Instante ahora);
  void seguir_salida(std::uint64_t fecha, Instante ahora);
  void terminar_salida(std::uint64_t fecha);
  void vaciar();

  OpcionesDeNodo opciones_;
  protocolo::ListaDeNodo lista_;
  protocolo::LibretaDeNodos libreta_;
  TopePorIp tope_;
  std::map<std::uint32_t, Entrante> entrantes_;
  std::unique_ptr<cifrado::ConfigTls> tls_;
  std::optional<SalidaElegida> destino_;
  red::Socket conectando_;
  std::unique_ptr<relay::ConexionDeConsulta> consulta_;
  std::unique_ptr<protocolo::IntercambioDeNodo> saliente_;
  bool contesto_ = false;
  Instante salida_desde_{};
  Instante proxima_salida_{};
  std::size_t rueda_ = 0;
  ...
};
```

## Lo que se usa (ya existe; no escribir nada de esto)

- `armar(marcos, ahora, salida)` (D2): arma cada marco, lo cuenta en la subida total por minuto y lo agrega a `salida`; da `false` si no hay lugar.
- `protocolo::vencer_fichas(ListaDeNodo&, std::uint64_t fecha)` y `std::size_t protocolo::comprobar_fichas(ListaDeNodo&, const ComprobadorDeNodo&, InstanteDeNodo ahora)` (`lista_de_nodo.h`; `InstanteDeNodo` es el mismo tipo que `Instante`).
- `protocolo::IntercambioDeNodo(ListaDeNodo&, const red::Direccion& quien, TopesDeIntercambio)`; `std::vector<MarcoDeNodo> empezar_llamando(std::uint64_t fecha, InstanteDeNodo ahora)`; `std::vector<MarcoDeNodo> recibir(TipoMensaje, gsl::span<const std::uint8_t>, std::uint64_t fecha, InstanteDeNodo ahora)`; `bool revisar_plazos(InstanteDeNodo)`; `terminado()`, `cortado()`, `corte()`.
- `enum class CorteDeNodo : std::uint8_t { ninguno, protocolo, reloj, mal_hecho, fuera_de_orden, no_pedido, bytes, tiempo, quieto };`
- `protocolo::kMaximoCuerpoNodo` (40960, `nodo_mensajes.h`); `protocolo::Marco { std::uint16_t tipo; std::vector<std::uint8_t> cuerpo; }`.
- `red::Socket red::empezar_a_conectar(const red::Direccion&)` (no bloquea; `valido()` falso si no pudo); `red::Conectando red::revisar_conexion(const red::Socket&)` con `enum class Conectando { esperar, listo, fallo }`. `red::Socket` se mueve y se vacía con `conectando_ = red::Socket{};`.
- `static std::unique_ptr<cifrado::ConfigTls> cifrado::ConfigTls::para_programa()` (TLS de cliente; puede dar nulo).
- `relay::ConexionDeConsulta(red::Socket socket, const red::Direccion& origen, const cifrado::ConfigTls& config, Instante limite, std::size_t maximo_cuerpo)`, con `enum class Avance { sigue, cifrada_recien, cortar };`, `Avance avanzar(Instante ahora, std::vector<protocolo::Marco>& marcos)`, `void mandar_armado(gsl::span<const std::uint8_t> marco)` (agrega bytes ya armados; acepta varios marcos seguidos), `bool exigir_huella(const cifrado::Huella&)`, `bool huella_confirmada() const`, `const red::Socket& socket() const`, `bool quiere_escribir() const`, `por_enviar()` (lo que falta mandar; `.empty()`), `bool datos_guardados() const`, `bool cortada() const`.
- `cifrado::Huella(const cifrado::Huella::Bytes&)` (constructor `explicit`).

## Qué hace cada función

**`atender(es_nodo, fecha, ahora)`:**
1. Si `!es_nodo`: `vaciar();` y vuelve (con el relay en uso, en la clásica o sin «Aparecer en la lista pública» no hay salida ni lista).
2. `protocolo::vencer_fichas(lista_, fecha);` y, si `opciones_.comprobador` tiene una función (`if (opciones_.comprobador)`: es un `std::function`, sin miembros), `protocolo::comprobar_fichas(lista_, opciones_.comprobador, ahora);`
3. Si `!destino_`: si `ahora < proxima_salida_`, vuelve. Si no: `proxima_salida_ = ahora + opciones_.cada;`, `destino_ = siguiente_de_la_rueda(opciones_.puertas, libreta_, rueda_);`; si sigue vacío, vuelve. `contesto_ = false; salida_desde_ = ahora; conectando_ = red::empezar_a_conectar(destino_->direccion);` y si `!conectando_.valido()`: `terminar_salida(fecha);` y vuelve.
4. `seguir_salida(fecha, ahora);`

**`mandar_salida(marcos, ahora)`:** `std::vector<std::uint8_t> bytes;` si `!armar(marcos, ahora, bytes)` devuelve `false` (sin lugar en la subida: se corta). Si `bytes` no está vacío, `consulta_->mandar_armado(bytes);`. Devuelve `!consulta_->cortada()`.

**`terminar_salida(fecha)`:** si `destino_` tiene valor: el otro contestó si `contesto_` es verdadero y NO pasa que `saliente_ && saliente_->cortado()` con corte `protocolo`, `reloj`, `mal_hecho`, `fuera_de_orden` o `no_pedido`; llama `al_terminar_salida(libreta_, *destino_, contesto, fecha);`. Después, siempre: `saliente_.reset(); consulta_.reset(); conectando_ = red::Socket{}; destino_.reset(); contesto_ = false;`.

**`vaciar()`:** `entrantes_.clear();` y lo mismo que el final de `terminar_salida` (sin tocar la libreta: `saliente_.reset(); consulta_.reset(); conectando_ = red::Socket{}; destino_.reset(); contesto_ = false;`). Si `!lista_.fichas.empty()`: `lista_ = protocolo::ListaDeNodo{};`. (Primero los intercambios, que guardan una referencia a la lista; después la lista.)

**`socket_de_salida()`:** si `consulta_`, `&consulta_->socket()`; si no, si `destino_ && conectando_.valido()`, `&conectando_`; si no, `nullptr`.

**`salida_quiere_escribir()`:** si `consulta_`, `consulta_->quiere_escribir() || !consulta_->por_enviar().empty()`; si no, `destino_.has_value() && conectando_.valido()` (para saber cuándo terminó de conectar).

## Reglas del área (docs/invariantes.md)

- **Con el relay en uso el servidor nunca es nodo** y **Con el relay en uso la ficha va por el relay:** con `es_nodo` falso no hay ninguna conexión saliente a un nodo ni a una puerta, y se cortan las que había. `es_nodo` lo calcula el servidor con `puede_ser_nodo` (relay en uso = `usar_relay && !relays.empty()`; el relay marcado sin relays cuenta como apagado).
- **La versión clásica nunca es nodo:** igual, por `es_nodo`.
- **La libreta guarda solo nodos públicos que contestaron directo:** `al_terminar_salida` llama a `anotar_nodo` solo con la dirección a la que uno se conectó y el otro contestó (la libreta rechaza 127.x, privadas, CGNAT y puerto bajo). Un nodo nunca contacta las direcciones que traen las fichas: la rueda sale solo de las puertas y de `libreta_.activos`.
- **Un nodo viejo que contesta no se cambia por uno nuevo** y **Una sola red no llena la libreta:** los cumple `anotar_nodo`/`anotar_fallo`; no escribir en la libreta de otra forma.
- **El intercambio de nodo solo acepta lo pedido y no se queda quieto:** todo lo que manda la salida pasa por `armar` (subida total por minuto, la misma de los entrantes); sin lugar, se corta. Plazos con `Instante`: 10 s para conectar, plazo total `intercambio.total + 10 s`, y `revisar_plazos` (10 s quieto, 60 s en total). `fecha` va solo a las fichas y al reloj.
- **Con el directorio caído el servidor anda igual** (mismo criterio): nada espera; una sola salida a la vez, cada una con plazo.
- **Por cajón solo viaja una ficha comprobada** y **La prueba de alcance va solo a quien pregunta:** la comprobación la hace `comprobar_fichas` con el comprobador que llega en las opciones (en este paso, sin comprobador no se comprueba nada).
- **Las pruebas solo contactan 127.x:** sin puertas de fábrica; la rueda vacía no conecta a nadie.

## Reglas de código

- Sin comentarios. Nada de `// namespace` al cerrar.
- Prohibido `memcpy`, `strcpy`, `sprintf`, `new`, `delete` y `reinterpret_cast`: `std::vector`, `std::make_unique`.
- No leer la hora adentro: `fecha` y `ahora` llegan como argumentos.
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX: `static_cast` en toda conversión que achique, nada de variables ni parámetros sin usar; un `switch` sobre `red::Conectando` cubre los tres casos.
- Lo más corto posible; sin líneas vacías de más.

## Qué no hacer

- No tocar ningún otro archivo ni agregar funciones a la cabecera.
- No escribir el constructor, `atender_hola`, `recibir`, `sigue`, `soltar`, `subir` ni `armar` (son del pedido p2p-3-D2).
- No resolver nombres (DNS), no abrir más de una salida a la vez y no conectar a ninguna dirección que no salga de `siguiente_de_la_rueda`.
- No escribir `seguir_salida` (pedido p2p-3-D3).
- Devolvé `src/server/nodo_salida_partes.cpp` entero.
