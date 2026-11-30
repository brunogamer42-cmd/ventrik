#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "directory/topes_directorio.h"
#include <doctest/doctest.h>

namespace {
using namespace ventrik;
using namespace ventrik::directorio;
using protocolo::MotivoDirectorio;

red::Direccion ip4(std::uint32_t a, std::uint32_t b, std::uint32_t c, std::uint32_t d, std::uint16_t puerto = 40000) {
  red::Direccion direccion;
  direccion.familia = red::Familia::ipv4;
  direccion.ipv4 = (a << 24) | (b << 16) | (c << 8) | d;
  direccion.puerto = puerto;
  return direccion;
}

red::Direccion ip6(std::uint8_t red_48, std::uint8_t subred, std::uint8_t host, std::uint16_t puerto = 40000) {
  red::Direccion direccion;
  direccion.familia = red::Familia::ipv6;
  direccion.ipv6 = {0x20, 0x01, 0x0D, 0xB8, 0x00, red_48, 0x00, subred, 0, 0, 0, 0, 0, 0, 0, host};
  direccion.puerto = puerto;
  return direccion;
}

red::Direccion de_la_prueba(std::uint32_t numero) { return ip4(100, 64, (numero >> 8) & 0xFF, numero & 0xFF); }

protocolo::RelayDeFicha relay_en(const red::Direccion& direccion, std::uint8_t marca = 1) {
  protocolo::RelayDeFicha relay;
  relay.huella[0] = marca;
  relay.camino.tipo = direccion.familia == red::Familia::ipv4 ? protocolo::TipoDeCamino::ipv4 : protocolo::TipoDeCamino::ipv6;
  relay.camino.direccion = direccion;
  return relay;
}

LugarDeFicha lugar_directo(const red::Direccion& origen) { return lugar_de(origen, std::nullopt); }

LugarDeFicha lugar_por_relay(const red::Direccion& origen, const protocolo::RelayDeFicha& relay) {
  return lugar_de(origen, relay);
}

void CHECK_NEGATIVA(const std::optional<Negativa>& negativa, MotivoDirectorio motivo, std::uint32_t segundos) {
  REQUIRE(negativa.has_value());
  CHECK(negativa->motivo == motivo);
  CHECK(negativa->segundos == segundos);
}

const Instante kInicio = Reloj::now();
}

TEST_CASE("CincoFichasDesdeUnaIpNoPasan") {
  OpcionesDirectorio opciones;
  TopesDeFichas topes(opciones, kInicio);
  const LugarDeFicha lugar = lugar_directo(ip4(203, 0, 113, 7));
  for (int i = 0; i < 4; ++i) {
    CHECK_FALSE(topes.admitir(lugar, Llenado{}, 300, kInicio).has_value());
    topes.sumar(lugar, false);
  }
  CHECK_NEGATIVA(topes.admitir(lugar, Llenado{}, 300, kInicio), MotivoDirectorio::demasiados_desde_tu_red, 3600);
  const LugarDeFicha otra = lugar_directo(ip4(203, 0, 113, 8));
  CHECK_FALSE(topes.admitir(otra, Llenado{}, 300, kInicio).has_value());
}

TEST_CASE("NueveFichasDesdeUnaRedNoPasan") {
  OpcionesDirectorio opciones;
  TopesDeFichas topes(opciones, kInicio);
  for (std::uint8_t subred = 0; subred < 8; ++subred) {
    const LugarDeFicha lugar = lugar_directo(ip6(1, subred, 1));
    CHECK_FALSE(topes.admitir(lugar, Llenado{}, 300, kInicio).has_value());
    topes.sumar(lugar, false);
  }
  CHECK_NEGATIVA(topes.admitir(lugar_directo(ip6(1, 8, 1)), Llenado{}, 300, kInicio),
                 MotivoDirectorio::demasiados_desde_tu_red, 3600);
  CHECK_FALSE(topes.admitir(lugar_directo(ip6(2, 0, 1)), Llenado{}, 300, kInicio).has_value());
}

TEST_CASE("TreintaYTresPorUnRelayNoPasan") {
  OpcionesDirectorio opciones;
  TopesDeFichas topes(opciones, kInicio);
  const protocolo::RelayDeFicha relay = relay_en(ip4(203, 0, 113, 9, 7703));
  Instante ahora = kInicio;
  for (std::uint32_t i = 0; i < 32; ++i) {
    const LugarDeFicha lugar = lugar_por_relay(de_la_prueba(i), relay);
    CHECK_FALSE(topes.admitir(lugar, Llenado{}, 300, ahora).has_value());
    topes.sumar(lugar, false);
    ahora += std::chrono::seconds(1);
  }
  CHECK_NEGATIVA(topes.admitir(lugar_por_relay(de_la_prueba(32), relay), Llenado{}, 300, ahora),
                 MotivoDirectorio::demasiados_desde_tu_red, 3600);
  const protocolo::RelayDeFicha otro = relay_en(ip4(203, 0, 113, 10, 7703));
  CHECK_FALSE(topes.admitir(lugar_por_relay(de_la_prueba(32), otro), Llenado{}, 300, ahora).has_value());
}

TEST_CASE("CincoPendientesPorRelayNoPasan") {
  OpcionesDirectorio opciones;
  TopesDeFichas topes(opciones, kInicio);
  const protocolo::RelayDeFicha relay = relay_en(ip4(203, 0, 113, 9, 7703));
  Instante ahora = kInicio;
  for (std::uint32_t i = 0; i < 4; ++i) {
    const LugarDeFicha lugar = lugar_por_relay(de_la_prueba(i), relay);
    CHECK_FALSE(topes.admitir(lugar, Llenado{}, 300, ahora).has_value());
    topes.sumar(lugar, true);
    ahora += std::chrono::seconds(1);
  }
  CHECK_NEGATIVA(topes.admitir(lugar_por_relay(de_la_prueba(4), relay), Llenado{}, 300, ahora),
                 MotivoDirectorio::demasiado_rapido, 60);
  topes.confirmar(lugar_por_relay(de_la_prueba(0), relay));
  CHECK_FALSE(topes.admitir(lugar_por_relay(de_la_prueba(4), relay), Llenado{}, 300, ahora).has_value());
}

TEST_CASE("DosPendientesPorRelayDesdeUnaIpNoPasan") {
  OpcionesDirectorio opciones;
  TopesDeFichas topes(opciones, kInicio);
  const protocolo::RelayDeFicha relay = relay_en(ip4(203, 0, 113, 9, 7703));
  const LugarDeFicha lugar = lugar_por_relay(de_la_prueba(1), relay);
  CHECK_FALSE(topes.admitir(lugar, Llenado{}, 300, kInicio).has_value());
  topes.sumar(lugar, true);
  CHECK_NEGATIVA(topes.admitir(lugar, Llenado{}, 300, kInicio + std::chrono::seconds(1)),
                 MotivoDirectorio::demasiado_rapido, 60);
  const LugarDeFicha de_otra_ip = lugar_por_relay(de_la_prueba(2), relay);
  CHECK_FALSE(topes.admitir(de_otra_ip, Llenado{}, 300, kInicio + std::chrono::seconds(1)).has_value());
}

TEST_CASE("TopePorRelayCuentaLaIpDelCamino") {
  const protocolo::RelayDeFicha uno = relay_en(ip4(203, 0, 113, 9, 7703));
  const protocolo::RelayDeFicha mismo_otro_puerto = relay_en(ip4(203, 0, 113, 9, 7704));
  const protocolo::RelayDeFicha otra_ip = relay_en(ip4(203, 0, 113, 11, 7703));
  const protocolo::RelayDeFicha otra_huella = relay_en(ip4(203, 0, 113, 9, 7703), 2);
  CHECK(clave_de_relay(uno) == clave_de_relay(mismo_otro_puerto));
  CHECK_FALSE(clave_de_relay(uno) == clave_de_relay(otra_ip));
  CHECK_FALSE(clave_de_relay(uno) == clave_de_relay(otra_huella));
  CHECK(clave_de_relay(uno).nombre.empty());

  const protocolo::RelayDeFicha v6_a = relay_en(ip6(1, 5, 1, 7703));
  const protocolo::RelayDeFicha v6_b = relay_en(ip6(1, 5, 9, 7703));
  const protocolo::RelayDeFicha v6_c = relay_en(ip6(1, 6, 1, 7703));
  CHECK(clave_de_relay(v6_a) == clave_de_relay(v6_b));
  CHECK_FALSE(clave_de_relay(v6_a) == clave_de_relay(v6_c));

  protocolo::RelayDeFicha por_nombre;
  por_nombre.huella[0] = 1;
  por_nombre.camino.tipo = protocolo::TipoDeCamino::nombre;
  por_nombre.camino.nombre = "Relay.Ejemplo.NET";
  por_nombre.camino.direccion.puerto = 7703;
  const ClaveDeRelay clave_nombre = clave_de_relay(por_nombre);
  CHECK(clave_nombre.nombre == "relay.ejemplo.net");
  CHECK(clave_nombre.ip == red::ClaveDeIp{});

  OpcionesDirectorio opciones;
  TopesDeFichas topes(opciones, kInicio);
  Instante ahora = kInicio;
  for (std::uint32_t i = 0; i < 4; ++i) {
    const LugarDeFicha lugar = lugar_por_relay(de_la_prueba(i), i % 2 == 0 ? uno : mismo_otro_puerto);
    CHECK_FALSE(topes.admitir(lugar, Llenado{}, 300, ahora).has_value());
    topes.sumar(lugar, true);
    ahora += std::chrono::seconds(1);
  }
  CHECK_NEGATIVA(topes.admitir(lugar_por_relay(de_la_prueba(4), mismo_otro_puerto), Llenado{}, 300, ahora),
                 MotivoDirectorio::demasiado_rapido, 60);
  CHECK_FALSE(topes.admitir(lugar_por_relay(de_la_prueba(4), otra_ip), Llenado{}, 300, ahora).has_value());
}

TEST_CASE("LlenoPorCantidad") {
  OpcionesDirectorio opciones;
  opciones.fichas = 3;
  TopesDeFichas topes(opciones, kInicio);
  const LugarDeFicha lugar = lugar_directo(ip4(203, 0, 113, 7));
  Llenado llenado;
  llenado.fichas = 2;
  CHECK_FALSE(topes.admitir(lugar, llenado, 300, kInicio).has_value());
  llenado.fichas = 3;
  CHECK_NEGATIVA(topes.admitir(lugar, llenado, 300, kInicio), MotivoDirectorio::lleno, 600);
}

TEST_CASE("LlenoPorBytes") {
  OpcionesDirectorio opciones;
  opciones.bytes_de_fichas = 1000;
  TopesDeFichas topes(opciones, kInicio);
  const LugarDeFicha lugar = lugar_directo(ip4(203, 0, 113, 7));
  Llenado llenado;
  llenado.bytes = 900;
  CHECK_FALSE(topes.admitir(lugar, llenado, 100, kInicio).has_value());
  CHECK_NEGATIVA(topes.admitir(lugar, llenado, 101, kInicio), MotivoDirectorio::lleno, 600);
}

TEST_CASE("PendientesConTopePropio") {
  OpcionesDirectorio opciones;
  TopesDeFichas topes(opciones, kInicio);
  const LugarDeFicha lugar = lugar_directo(ip4(203, 0, 113, 7));
  Llenado llenado;
  llenado.pendientes = 199;
  CHECK_FALSE(topes.admitir(lugar, llenado, 300, kInicio).has_value());
  llenado.pendientes = 200;
  CHECK_NEGATIVA(topes.admitir(lugar, llenado, 300, kInicio), MotivoDirectorio::demasiado_rapido, 60);

  llenado = Llenado{};
  llenado.bytes_pendientes = 131072 - 300;
  CHECK_FALSE(topes.admitir(lugar, llenado, 300, kInicio).has_value());
  CHECK_NEGATIVA(topes.admitir(lugar, llenado, 301, kInicio), MotivoDirectorio::demasiado_rapido, 60);
}

TEST_CASE("NuevasMuyRapidoEsDemasiadoRapido") {
  OpcionesDirectorio opciones;
  opciones.fichas_por_ip = 100;
  TopesDeFichas topes(opciones, kInicio);
  const LugarDeFicha lugar = lugar_directo(ip4(203, 0, 113, 7));
  for (int i = 0; i < 4; ++i) {
    CHECK_FALSE(topes.admitir(lugar, Llenado{}, 300, kInicio).has_value());
  }
  const auto negativa = topes.admitir(lugar, Llenado{}, 300, kInicio);
  REQUIRE(negativa.has_value());
  CHECK(negativa->motivo == MotivoDirectorio::demasiado_rapido);
  CHECK(negativa->segundos >= 1);
  CHECK(negativa->segundos <= 15);
  CHECK_FALSE(topes.admitir(lugar, Llenado{}, 300, kInicio + std::chrono::seconds(16)).has_value());

  OpcionesDirectorio con_total_chico;
  con_total_chico.nuevas_por_segundo = 2;
  TopesDeFichas total(con_total_chico, kInicio);
  CHECK_FALSE(total.admitir(lugar_directo(de_la_prueba(1)), Llenado{}, 300, kInicio).has_value());
  CHECK_FALSE(total.admitir(lugar_directo(de_la_prueba(2)), Llenado{}, 300, kInicio).has_value());
  const auto tercera = total.admitir(lugar_directo(de_la_prueba(3)), Llenado{}, 300, kInicio);
  REQUIRE(tercera.has_value());
  CHECK(tercera->motivo == MotivoDirectorio::demasiado_rapido);
  CHECK(tercera->segundos >= 1);
}

TEST_CASE("CastigoDeUnaIpSeCumple") {
  OpcionesDirectorio opciones;
  TopesDeFichas topes(opciones, kInicio);
  const LugarDeFicha lugar = lugar_directo(ip4(203, 0, 113, 7));
  topes.castigar(lugar.ip, kInicio);
  const auto negativa = topes.admitir(lugar, Llenado{}, 300, kInicio + std::chrono::seconds(100));
  REQUIRE(negativa.has_value());
  CHECK(negativa->motivo == MotivoDirectorio::demasiado_rapido);
  CHECK(negativa->segundos >= 499);
  CHECK(negativa->segundos <= 500);
  CHECK_FALSE(topes.admitir(lugar, Llenado{}, 300, kInicio + std::chrono::seconds(601)).has_value());
  CHECK_FALSE(topes.admitir(lugar_directo(ip4(203, 0, 113, 8)), Llenado{}, 300, kInicio).has_value());
}

TEST_CASE("RestarSacaLaIpDeLaTabla") {
  OpcionesDirectorio opciones;
  TopesDeFichas topes(opciones, kInicio);
  const protocolo::RelayDeFicha relay = relay_en(ip4(203, 0, 113, 9, 7703));
  const LugarDeFicha lugar = lugar_por_relay(de_la_prueba(1), relay);
  CHECK_FALSE(topes.tiene(lugar.ip));
  topes.sumar(lugar, true);
  CHECK(topes.tiene(lugar.ip));
  topes.confirmar(lugar);
  CHECK(topes.tiene(lugar.ip));
  topes.restar(lugar, false);
  CHECK_FALSE(topes.tiene(lugar.ip));
  topes.sumar(lugar, true);
  topes.restar(lugar, true);
  CHECK_FALSE(topes.tiene(lugar.ip));
}

TEST_CASE("MoverAUnaIpLlenaNoPasa") {
  OpcionesDirectorio opciones;
  TopesDeFichas topes(opciones, kInicio);
  const protocolo::RelayDeFicha relay = relay_en(ip4(203, 0, 113, 9, 7703));
  const LugarDeFicha de = lugar_por_relay(de_la_prueba(1), relay);
  const LugarDeFicha llena = lugar_directo(de_la_prueba(2));
  const LugarDeFicha libre = lugar_por_relay(de_la_prueba(3), relay);
  topes.sumar(de, false);
  for (int i = 0; i < 4; ++i) {
    topes.sumar(llena, false);
  }
  CHECK_NEGATIVA(topes.mover(de, lugar_por_relay(de_la_prueba(2), relay), false), MotivoDirectorio::demasiados_desde_tu_red,
                 3600);
  CHECK(topes.tiene(de.ip));
  CHECK_FALSE(topes.mover(de, libre, false).has_value());
  CHECK_FALSE(topes.tiene(de.ip));
  CHECK(topes.tiene(libre.ip));
}

TEST_CASE("TablaDeIpsConTope") {
  OpcionesDirectorio opciones;
  opciones.nuevas_por_segundo = 1000000;
  opciones.fichas_por_ip = 1000;
  TopesDeFichas topes(opciones, kInicio);
  for (std::uint32_t i = 0; i < kMaximoIpsDeTopes; ++i) {
    CHECK_FALSE(topes.admitir(lugar_directo(de_la_prueba(i)), Llenado{}, 300, kInicio).has_value());
  }
  const LugarDeFicha nueva = lugar_directo(de_la_prueba(static_cast<std::uint32_t>(kMaximoIpsDeTopes)));
  const auto negativa = topes.admitir(nueva, Llenado{}, 300, kInicio);
  REQUIRE(negativa.has_value());
  CHECK(negativa->motivo == MotivoDirectorio::demasiado_rapido);
  CHECK(negativa->segundos >= 1);
  CHECK_FALSE(topes.admitir(nueva, Llenado{}, 300, kInicio + std::chrono::seconds(120)).has_value());
}
