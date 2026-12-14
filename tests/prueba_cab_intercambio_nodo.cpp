#include <chrono>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <vector>

#include "common/protocol/intercambio_nodo.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::protocolo;

using Marcos = std::vector<MarcoDeNodo>;

static_assert(kRelojDeNodo == 7200, "");
static_assert(std::is_same<std::underlying_type<CorteDeNodo>::type, std::uint8_t>::value, "");
static_assert(std::is_same<decltype(MarcoDeNodo::tipo), TipoMensaje>::value, "");
static_assert(std::is_same<decltype(MarcoDeNodo::cuerpo), std::vector<std::uint8_t>>::value, "");
static_assert(std::is_same<decltype(TopesDeIntercambio::total), std::chrono::seconds>::value, "");
static_assert(std::is_same<decltype(TopesDeIntercambio::quieto), std::chrono::seconds>::value, "");
static_assert(std::is_same<decltype(TopesDeIntercambio::recibidos), std::size_t>::value, "");
static_assert(std::is_same<decltype(TopesDeIntercambio::mandados), std::size_t>::value, "");
static_assert(std::is_same<decltype(&reloj_de_nodo_cerca), bool (*)(std::uint64_t, std::uint64_t)>::value, "");
static_assert(std::is_constructible<IntercambioDeNodo, ListaDeNodo&, const red::Direccion&>::value, "");
static_assert(std::is_constructible<IntercambioDeNodo, ListaDeNodo&, const red::Direccion&, TopesDeIntercambio>::value,
              "");
static_assert(std::is_same<decltype(&IntercambioDeNodo::empezar_llamando),
                           Marcos (IntercambioDeNodo::*)(std::uint64_t, InstanteDeNodo)>::value,
              "");
static_assert(std::is_same<decltype(&IntercambioDeNodo::empezar_atendiendo),
                           Marcos (IntercambioDeNodo::*)(const NodoHola&, std::uint64_t, InstanteDeNodo)>::value,
              "");
static_assert(std::is_same<decltype(&IntercambioDeNodo::recibir),
                           Marcos (IntercambioDeNodo::*)(TipoMensaje, gsl::span<const std::uint8_t>, std::uint64_t,
                                                         InstanteDeNodo)>::value,
              "");
static_assert(std::is_same<decltype(&IntercambioDeNodo::revisar_plazos), bool (IntercambioDeNodo::*)(InstanteDeNodo)>::value,
              "");
static_assert(std::is_same<decltype(&IntercambioDeNodo::terminado), bool (IntercambioDeNodo::*)() const>::value, "");
static_assert(std::is_same<decltype(&IntercambioDeNodo::cortado), bool (IntercambioDeNodo::*)() const>::value, "");
static_assert(std::is_same<decltype(&IntercambioDeNodo::corte), CorteDeNodo (IntercambioDeNodo::*)() const>::value, "");
static_assert(std::is_same<decltype(&IntercambioDeNodo::bytes_recibidos), std::size_t (IntercambioDeNodo::*)() const>::value,
              "");
static_assert(std::is_same<decltype(&IntercambioDeNodo::bytes_mandados), std::size_t (IntercambioDeNodo::*)() const>::value,
              "");

TEST_CASE("CabIntercambioNodo") {
  const TopesDeIntercambio topes;
  CHECK(topes.total == std::chrono::seconds(60));
  CHECK(topes.quieto == std::chrono::seconds(10));
  CHECK(topes.recibidos == 1048576u);
  CHECK(topes.mandados == 1048576u);
  CHECK(static_cast<int>(CorteDeNodo::ninguno) == 0);
  CHECK(static_cast<int>(CorteDeNodo::no_pedido) == 5);
  CHECK(static_cast<int>(CorteDeNodo::quieto) == 8);
  CHECK(reloj_de_nodo_cerca(1000, 8200));
  CHECK(reloj_de_nodo_cerca(8200, 1000));
  CHECK_FALSE(reloj_de_nodo_cerca(1000, 8201));
  CHECK_FALSE(reloj_de_nodo_cerca(8201, 1000));
  const MarcoDeNodo marco;
  CHECK(marco.tipo == TipoMensaje::nodo_listo);
  CHECK(marco.cuerpo.empty());
  ListaDeNodo lista;
  const IntercambioDeNodo intercambio(lista, red::Direccion{});
  CHECK_FALSE(intercambio.cortado());
  CHECK_FALSE(intercambio.terminado());
  CHECK(intercambio.corte() == CorteDeNodo::ninguno);
  CHECK(intercambio.bytes_recibidos() == 0u);
  CHECK(intercambio.bytes_mandados() == 0u);
}
