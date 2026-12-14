#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <vector>

#include "common/protocol/libreta_nodos.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::protocolo;

using IdDeNodo = cifrado::Huella::Bytes;

static_assert(kNodosPorCubeta == 8, "");
static_assert(kEsperaPorCubeta == 2, "");
static_assert(kNodosDeUnaRedPorCubeta == 2, "");
static_assert(kNodosDeUnaRedEnLibreta == 8, "");
static_assert(kMaximoNodosEnLibreta == 256, "");
static_assert(kMaximoNodosEnEspera == 64, "");
static_assert(kFallosParaSacarNodo == 3, "");
static_assert(std::is_same<decltype(Nodo::id), IdDeNodo>::value, "");
static_assert(std::is_same<decltype(Nodo::direccion), red::Direccion>::value, "");
static_assert(std::is_same<decltype(Nodo::visto), std::uint64_t>::value, "");
static_assert(std::is_same<decltype(Nodo::fallos), std::uint8_t>::value, "");
static_assert(std::is_same<decltype(LibretaDeNodos::propia), IdDeNodo>::value, "");
static_assert(std::is_same<decltype(LibretaDeNodos::activos), std::vector<Nodo>>::value, "");
static_assert(std::is_same<decltype(LibretaDeNodos::espera), std::vector<Nodo>>::value, "");
static_assert(std::is_same<std::underlying_type<Anotado>::type, std::uint8_t>::value, "");
static_assert(std::is_same<decltype(&cubeta_de), std::size_t (*)(const IdDeNodo&, const IdDeNodo&)>::value, "");
static_assert(std::is_same<decltype(&red_del_nodo), red::ClaveDeIp (*)(const red::Direccion&)>::value, "");
static_assert(std::is_same<decltype(&anotar_nodo),
                           Anotado (*)(LibretaDeNodos&, const IdDeNodo&, const red::Direccion&, std::uint64_t)>::value,
              "");
static_assert(std::is_same<decltype(&anotar_fallo), void (*)(LibretaDeNodos&, const IdDeNodo&)>::value, "");
static_assert(std::is_same<decltype(&nodos_mas_cercanos),
                           std::vector<Nodo> (*)(const LibretaDeNodos&, const IdDeNodo&, std::size_t)>::value,
              "");
static_assert(std::is_same<decltype(&escribir_libreta), void (*)(Escritor&, const LibretaDeNodos&)>::value, "");
static_assert(std::is_same<decltype(&leer_libreta), void (*)(Lector&, LibretaDeNodos&)>::value, "");

TEST_CASE("CabLibretaNodos") {
  CHECK(kCubetaPropia == 256);
  CHECK(static_cast<int>(Anotado::agregado) == 0);
  CHECK(static_cast<int>(Anotado::rechazado) == 3);
  const Nodo nodo{};
  CHECK(nodo.visto == 0);
  CHECK(nodo.fallos == 0);
}
