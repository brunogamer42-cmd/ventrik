#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <type_traits>
#include <vector>

#include "common/protocol/lista_de_nodo.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::protocolo;

using HuellaDeFicha = cifrado::Huella::Bytes;

static_assert(std::is_same<InstanteDeNodo, std::chrono::steady_clock::time_point>::value, "");
static_assert(std::is_same<ResumenesDeNodo, std::array<std::uint64_t, 64>>::value, "");
static_assert(std::is_same<decltype(TopesDeNodo::fichas), std::size_t>::value, "");
static_assert(std::is_same<decltype(TopesDeNodo::espera_de_comprobacion), std::chrono::seconds>::value, "");
static_assert(std::is_same<std::underlying_type<EstadoDeFicha>::type, std::uint8_t>::value, "");
static_assert(std::is_same<std::underlying_type<Admision>::type, std::uint8_t>::value, "");
static_assert(std::is_same<decltype(FichaDeNodo::ficha), FichaFirmada>::value, "");
static_assert(std::is_same<decltype(FichaDeNodo::comprobacion), EstadoDeFicha>::value, "");
static_assert(std::is_same<decltype(FichaDeNodo::red_de_quien_la_paso), red::ClaveDeIp>::value, "");
static_assert(std::is_same<decltype(FichaDeNodo::comprobada_en), InstanteDeNodo>::value, "");
static_assert(std::is_same<decltype(HuellaYFecha::huella), HuellaDeFicha>::value, "");
static_assert(std::is_same<decltype(HuellaYFecha::fecha), std::uint64_t>::value, "");
static_assert(std::is_same<decltype(ListaDeNodo::topes), TopesDeNodo>::value, "");
static_assert(std::is_same<decltype(ListaDeNodo::fichas), std::map<HuellaDeFicha, FichaDeNodo>>::value, "");
static_assert(std::is_same<decltype(ListaDeNodo::resumen), ResumenesDeNodo>::value, "");
static_assert(std::is_same<decltype(ListaDeNodo::cambio), std::array<bool, 64>>::value, "");
static_assert(std::is_same<decltype(ListaDeNodo::comprobado_por_ip), std::map<DestinoDeNodo, InstanteDeNodo>>::value,
              "");
static_assert(std::is_same<decltype(ListaDeNodo::comprobado_por_red),
                           std::map<DestinoDeNodo, std::vector<InstanteDeNodo>>>::value,
              "");
static_assert(std::is_same<decltype(ListaDeNodo::comprobaciones), std::deque<InstanteDeNodo>>::value, "");
static_assert(std::is_same<decltype(&destino_de), DestinoDeNodo (*)(const FichaPublica&, bool)>::value, "");
static_assert(std::is_same<decltype(&admitir_ficha), Admision (*)(ListaDeNodo&, const FichaFirmada&,
                                                                  const red::Direccion&, std::uint64_t,
                                                                  InstanteDeNodo)>::value,
              "");
static_assert(std::is_same<decltype(&vencer_fichas), void (*)(ListaDeNodo&, std::uint64_t)>::value, "");
static_assert(std::is_same<decltype(&comprobar_fichas),
                           std::size_t (*)(ListaDeNodo&, const ComprobadorDeNodo&, InstanteDeNodo)>::value,
              "");
static_assert(std::is_same<decltype(&cajon_de), std::size_t (*)(const HuellaDeFicha&)>::value, "");
static_assert(std::is_same<decltype(&resumenes), ResumenesDeNodo (*)(ListaDeNodo&, std::uint64_t)>::value, "");
static_assert(std::is_same<decltype(&cajones_distintos),
                           std::uint64_t (*)(const ResumenesDeNodo&, const ResumenesDeNodo&)>::value,
              "");
static_assert(std::is_same<decltype(&indice_de_cajon),
                           std::vector<HuellaYFecha> (*)(const ListaDeNodo&, std::size_t)>::value,
              "");
static_assert(std::is_same<decltype(&que_me_falta), std::vector<HuellaDeFicha> (*)(
                                                        const ListaDeNodo&, const std::vector<HuellaYFecha>&)>::value,
              "");
static_assert(std::is_same<decltype(&fichas_pedidas),
                           std::vector<FichaFirmada> (*)(const ListaDeNodo&, const std::vector<HuellaDeFicha>&)>::value,
              "");

TEST_CASE("CabListaDeNodo") {
  const TopesDeNodo topes;
  CHECK(topes.fichas == 2000);
  CHECK(topes.por_cajon == 128);
  CHECK(topes.por_ip == 4);
  CHECK(topes.por_red == 8);
  CHECK(topes.por_relay == 32);
  CHECK(topes.fallos_recordados == 256);
  CHECK(topes.pendientes_por_red == 256);
  CHECK(topes.comprobaciones_por_red == 8);
  CHECK(topes.comprobaciones_por_minuto == 20);
  CHECK(topes.espera_de_comprobacion == std::chrono::seconds(1800));
  CHECK(static_cast<int>(EstadoDeFicha::sin_comprobar) == 0);
  CHECK(static_cast<int>(EstadoDeFicha::fallo) == 2);
  CHECK(static_cast<int>(Admision::nueva) == 0);
  CHECK(static_cast<int>(Admision::invalida) == 9);
  const ListaDeNodo lista;
  CHECK(lista.fichas.empty());
  CHECK(lista.resumen[0] == 0);
  CHECK_FALSE(lista.cambio[63]);
  const FichaDeNodo guardada;
  CHECK(guardada.comprobacion == EstadoDeFicha::sin_comprobar);
  CHECK(guardada.comprobada_en == InstanteDeNodo{});
  DestinoDeNodo a;
  DestinoDeNodo b;
  b.nombre = "relay.ventrik.example";
  CHECK(a == DestinoDeNodo{});
  CHECK(a < b);
  CHECK_FALSE(b < a);
}
