#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <vector>

#include "common/protocol/nodo_mensajes.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::protocolo;

using HuellaDeNodo = cifrado::Huella::Bytes;
using ResumenesDeNodo = std::array<std::uint64_t, 64>;

static_assert(kCajonesDeNodo == 64, "");
static_assert(kMaximoFichasPorCajon == 128, "");
static_assert(kMaximoFichasPorPedido == 8, "");
static_assert(kMaximoCuerpoNodo == 40960, "");
static_assert(kProtocoloDeNodo == 1, "");
static_assert(std::is_same<decltype(kCajonesDeNodo), const std::size_t>::value, "");
static_assert(std::is_same<decltype(kProtocoloDeNodo), const std::uint16_t>::value, "");
static_assert(std::is_same<decltype(NodoHola::protocolo_minimo), std::uint16_t>::value, "");
static_assert(std::is_same<decltype(NodoHola::protocolo_maximo), std::uint16_t>::value, "");
static_assert(std::is_same<decltype(NodoHola::ahora), std::uint64_t>::value, "");
static_assert(std::is_same<decltype(NodoHola::fichas), std::uint16_t>::value, "");
static_assert(std::is_same<decltype(NodoHola::resumenes), ResumenesDeNodo>::value, "");
static_assert(std::is_same<decltype(NodoCajones::protocolo), std::uint16_t>::value, "");
static_assert(std::is_same<decltype(NodoCajones::ahora), std::uint64_t>::value, "");
static_assert(std::is_same<decltype(NodoCajones::fichas), std::uint16_t>::value, "");
static_assert(std::is_same<decltype(NodoCajones::mascara), std::uint64_t>::value, "");
static_assert(std::is_same<decltype(EntradaDeIndiceDeNodo::huella), HuellaDeNodo>::value, "");
static_assert(std::is_same<decltype(EntradaDeIndiceDeNodo::fecha), std::uint64_t>::value, "");
static_assert(std::is_same<decltype(NodoIndice::cajon), std::uint8_t>::value, "");
static_assert(std::is_same<decltype(NodoIndice::entradas), std::vector<EntradaDeIndiceDeNodo>>::value, "");
static_assert(std::is_same<decltype(NodoPedirFichas::huellas), std::vector<HuellaDeNodo>>::value, "");
static_assert(std::is_same<decltype(NodoFichas::fichas), std::vector<FichaFirmada>>::value, "");
static_assert(std::is_empty<NodoListo>::value, "");
static_assert(sizeof(static_cast<void (*)(Escritor&, const NodoHola&)>(&escribir)) > 0, "");
static_assert(sizeof(static_cast<void (*)(Lector&, NodoHola&)>(&leer)) > 0, "");
static_assert(sizeof(static_cast<void (*)(Escritor&, const NodoCajones&)>(&escribir)) > 0, "");
static_assert(sizeof(static_cast<void (*)(Lector&, NodoCajones&)>(&leer)) > 0, "");
static_assert(sizeof(static_cast<void (*)(Escritor&, const NodoIndice&)>(&escribir)) > 0, "");
static_assert(sizeof(static_cast<void (*)(Lector&, NodoIndice&)>(&leer)) > 0, "");
static_assert(sizeof(static_cast<void (*)(Escritor&, const NodoPedirFichas&)>(&escribir)) > 0, "");
static_assert(sizeof(static_cast<void (*)(Lector&, NodoPedirFichas&)>(&leer)) > 0, "");
static_assert(sizeof(static_cast<void (*)(Escritor&, const NodoFichas&)>(&escribir)) > 0, "");
static_assert(sizeof(static_cast<void (*)(Lector&, NodoFichas&)>(&leer)) > 0, "");
static_assert(sizeof(static_cast<void (*)(Escritor&, const NodoListo&)>(&escribir)) > 0, "");
static_assert(sizeof(static_cast<void (*)(Lector&, NodoListo&)>(&leer)) > 0, "");

TEST_CASE("CabNodoMensajes") {
  const NodoHola hola{};
  CHECK(hola.protocolo_minimo == 1);
  CHECK(hola.protocolo_maximo == 1);
  CHECK(hola.ahora == 0);
  CHECK(hola.fichas == 0);
  CHECK(hola.resumenes == ResumenesDeNodo{});
  const NodoCajones cajones{};
  CHECK(cajones.protocolo == 1);
  CHECK(cajones.mascara == 0);
  const NodoIndice indice{};
  CHECK(indice.cajon == 0);
  CHECK(indice.entradas.empty());
  const EntradaDeIndiceDeNodo entrada{};
  CHECK(entrada.huella == HuellaDeNodo{});
  CHECK(entrada.fecha == 0);
  CHECK(NodoPedirFichas{}.huellas.empty());
  CHECK(NodoFichas{}.fichas.empty());
}
