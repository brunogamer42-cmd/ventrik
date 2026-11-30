#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>

#include "directory/topes_directorio.h"
#include <doctest/doctest.h>

namespace {
using namespace ventrik;
using namespace ventrik::directorio;

static_assert(kMaximoIpsDeTopes == 4096);
static_assert(std::is_same_v<decltype(kMaximoIpsDeTopes), const std::size_t>);

static_assert(std::is_same_v<decltype(ClaveDeRelay::huella), cifrado::Huella::Bytes>);
static_assert(std::is_same_v<decltype(ClaveDeRelay::ip), red::ClaveDeIp>);
static_assert(std::is_same_v<decltype(ClaveDeRelay::nombre), std::string>);

static_assert(std::is_same_v<decltype(LugarDeFicha::ip), red::ClaveDeIp>);
static_assert(std::is_same_v<decltype(LugarDeFicha::bloque), red::ClaveDeIp>);
static_assert(std::is_same_v<decltype(LugarDeFicha::relay), std::optional<ClaveDeRelay>>);

static_assert(std::is_same_v<decltype(Llenado::fichas), std::size_t>);
static_assert(std::is_same_v<decltype(Llenado::bytes), std::size_t>);
static_assert(std::is_same_v<decltype(Llenado::pendientes), std::size_t>);
static_assert(std::is_same_v<decltype(Llenado::bytes_pendientes), std::size_t>);

static_assert(std::is_same_v<decltype(Negativa::motivo), protocolo::MotivoDirectorio>);
static_assert(std::is_same_v<decltype(Negativa::segundos), std::uint32_t>);

static_assert(std::is_same_v<decltype(LugarDeConsulta::ip), red::ClaveDeIp>);
static_assert(std::is_same_v<decltype(LugarDeConsulta::bloque), red::ClaveDeIp>);
static_assert(std::is_same_v<decltype(LugarDeConsulta::reservada), bool>);

static_assert(std::is_same_v<decltype(clave_de_relay), ClaveDeRelay(const protocolo::RelayDeFicha&)>);
static_assert(std::is_same_v<decltype(lugar_de),
                             LugarDeFicha(const red::Direccion&, const std::optional<protocolo::RelayDeFicha>&)>);

static_assert(std::is_constructible_v<TopesDeFichas, const OpcionesDirectorio&, Instante>);
static_assert(std::is_constructible_v<TopesDeLista, const OpcionesDirectorio&, Instante>);
static_assert(std::is_constructible_v<TopesDeConsultas, const OpcionesDirectorio&>);
static_assert(!std::is_default_constructible_v<TopesDeFichas>);
static_assert(!std::is_default_constructible_v<TopesDeLista>);
static_assert(!std::is_default_constructible_v<TopesDeConsultas>);

static_assert(std::is_same_v<decltype(&TopesDeFichas::admitir),
                             std::optional<Negativa> (TopesDeFichas::*)(const LugarDeFicha&, const Llenado&,
                                                                        std::size_t, Instante)>);
static_assert(std::is_same_v<decltype(&TopesDeFichas::mover),
                             std::optional<Negativa> (TopesDeFichas::*)(const LugarDeFicha&, const LugarDeFicha&, bool)>);
static_assert(std::is_same_v<decltype(&TopesDeFichas::sumar), void (TopesDeFichas::*)(const LugarDeFicha&, bool)>);
static_assert(std::is_same_v<decltype(&TopesDeFichas::confirmar), void (TopesDeFichas::*)(const LugarDeFicha&)>);
static_assert(std::is_same_v<decltype(&TopesDeFichas::restar), void (TopesDeFichas::*)(const LugarDeFicha&, bool)>);
static_assert(std::is_same_v<decltype(&TopesDeFichas::castigar), void (TopesDeFichas::*)(const red::ClaveDeIp&, Instante)>);
static_assert(std::is_same_v<decltype(&TopesDeFichas::tiene), bool (TopesDeFichas::*)(const red::ClaveDeIp&) const>);

static_assert(std::is_same_v<decltype(&TopesDeLista::pedir),
                             std::optional<std::uint32_t> (TopesDeLista::*)(const red::Direccion&, std::size_t, Instante)>);

static_assert(std::is_same_v<decltype(&TopesDeConsultas::entrar),
                             std::optional<LugarDeConsulta> (TopesDeConsultas::*)(const red::Direccion&, bool)>);
static_assert(std::is_same_v<decltype(&TopesDeConsultas::salir), void (TopesDeConsultas::*)(const LugarDeConsulta&)>);
static_assert(std::is_same_v<decltype(&TopesDeConsultas::empezar_lista), bool (TopesDeConsultas::*)()>);
static_assert(std::is_same_v<decltype(&TopesDeConsultas::terminar_lista), void (TopesDeConsultas::*)()>);
static_assert(std::is_same_v<decltype(&TopesDeConsultas::cuantas), std::size_t (TopesDeConsultas::*)() const>);
}

TEST_CASE("CabTopesDirectorio: valores por defecto") {
  const Llenado llenado;
  CHECK(llenado.fichas == 0);
  CHECK(llenado.bytes == 0);
  CHECK(llenado.pendientes == 0);
  CHECK(llenado.bytes_pendientes == 0);

  const Negativa negativa;
  CHECK(negativa.motivo == protocolo::MotivoDirectorio::no_permitido);
  CHECK(negativa.segundos == 0);

  const LugarDeConsulta lugar;
  CHECK_FALSE(lugar.reservada);

  const LugarDeFicha ficha;
  CHECK_FALSE(ficha.relay.has_value());
}

TEST_CASE("CabTopesDirectorio: orden e igualdad de ClaveDeRelay") {
  ClaveDeRelay a;
  ClaveDeRelay b;
  CHECK(a == b);
  CHECK_FALSE(a < b);

  b.nombre = "relay";
  CHECK_FALSE(a == b);
  CHECK(a < b);

  ClaveDeRelay c;
  c.huella[0] = 1;
  CHECK(b < c);
  CHECK_FALSE(c < b);

  ClaveDeRelay d;
  d.ip[15] = 1;
  CHECK(a < d);
  CHECK(d < c);

  std::map<ClaveDeRelay, int> mapa;
  mapa[a] = 1;
  mapa[b] = 2;
  mapa[c] = 3;
  mapa[d] = 4;
  CHECK(mapa.size() == 4);
}
