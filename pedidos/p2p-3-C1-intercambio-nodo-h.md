# Pedido p2p-3-C1: `src/common/protocol/intercambio_nodo.h` (archivo nuevo)

Lista de PC a PC, paso 3: el servidor como nodo. El intercambio entre dos nodos como máquina de estados SIN sockets, sin hilos y sin reloj propio: el servidor le pasa los marcos que llegan (`recibir`) y manda los que devuelve. `fecha` (segundos de la PC) sirve solo para las fechas de las fichas y para comparar relojes; los plazos usan `InstanteDeNodo` (reloj monótono). Este archivo solo declara: los cuerpos los escriben p2p-3-C3 (`intercambio_nodo_lados.cpp`: arranque de cada lado, plazos, `cortar`, `mandar`) y p2p-3-C2 (`intercambio_nodo.cpp`: `recibir` y los mensajes 127 a 131).

**Depende de p2p-3-A1** (`nodo_mensajes.h`) y **p2p-3-B1** (`lista_de_nodo.h`): se corre recién cuando los dos están promovidos.

Archivo nuevo: `src/common/protocol/intercambio_nodo.h`. Es exactamente esto (sin comentarios):

```cpp
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <set>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/huella.h"
#include "common/protocol/bytes.h"
#include "common/protocol/lista_de_nodo.h"
#include "common/protocol/mensajes.h"
#include "common/protocol/nodo_mensajes.h"
#include "common/red/red.h"

namespace ventrik::protocolo {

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

}
```

## Lo que se usa (ya existe; no escribir nada de esto)

- `src/common/protocol/mensajes.h:13` `enum class TipoMensaje : std::uint16_t` con `nodo_hola = 126`, `nodo_cajones = 127`, `nodo_indice = 128`, `nodo_pedir_fichas = 129`, `nodo_fichas = 130`, `nodo_listo = 131` (namespace `ventrik::protocolo`).
- `src/common/protocol/bytes.h` `class Lector` y `class Escritor` (namespace `ventrik::protocolo`; incluye `<gsl/gsl>`).
- `src/common/protocol/nodo_mensajes.h` (p2p-3-A1): `NodoHola` y `kProtocoloDeNodo`.
- `src/common/protocol/lista_de_nodo.h` (p2p-3-B1): `ListaDeNodo` e `InstanteDeNodo` (`std::chrono::steady_clock::time_point`).
- `src/common/red/red.h:23` `struct Direccion` (namespace `ventrik::red`).
- `src/common/cifrado/huella.h:18`: `cifrado::Huella::Bytes` es `std::array<std::uint8_t, 32>` (tiene `<`, sirve de clave de `std::set`).

## Reglas del área (docs/invariantes.md)

- **El intercambio de nodo solo acepta lo pedido y no se queda quieto:** un 130 con una ficha que nadie pidió, un 128 de un cajón fuera de la máscara o repetido, o un 129 de algo que no se mandó cortan el intercambio. Los dos lados cortan si el reloj del otro (126 o 127) está a más de 7.200 s. Un intercambio sin ningún marco en 10 s se corta, y a los 60 s siempre. Todo lo que manda el nodo cuenta para la subida total por minuto (eso lo lleva el servidor, paso D); sin lugar, se corta. Los topes y plazos usan `InstanteDeNodo`, nunca la fecha de la PC.
- **Con el relay en uso el servidor nunca es nodo:** lo decide `puede_ser_nodo` en el servidor; este archivo no toca la red.
- **Las fichas sin comprobar no llenan la lista del nodo**, **Las comprobaciones por cajón tienen tope total y por red** y **Una renovación con la misma dirección sigue comprobada:** son de la lista (`admitir_ficha`, `comprobar_fichas`); el intercambio solo llama a `admitir_ficha` con lo recibido.
- Protocolo: campos de tamaño fijo, little-endian, nunca un struct tal como está en memoria; toda longitud se valida antes de leer o copiar.

## Qué no hacer

- Nada de comentarios, ninguna otra cosa en el archivo, nada de `// namespace` al cerrar.
- No agregar ni sacar miembros, funciones, valores por defecto ni constantes.
- Compila en VS2017 (v141_xp) y VS2022 con /W4 /WX.
- Devolvé `src/common/protocol/intercambio_nodo.h` entero.
