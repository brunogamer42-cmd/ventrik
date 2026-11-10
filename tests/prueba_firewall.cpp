#include <cstdint>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include <windows.h>

#include "common/protocol/hostear.h"
#include "common/sin_administrador.h"
#include "server/firewall.h"
#include <doctest/doctest.h>

namespace {

using ventrik::protocolo::SalidaServidor;
using ventrik::servidor::EstadoDelFirewall;
using ventrik::servidor::ReglaDeFirewall;

constexpr int kUsoFirewall = static_cast<int>(SalidaServidor::uso);
constexpr int kErrorFirewall = static_cast<int>(SalidaServidor::error);

void regla_es(const ReglaDeFirewall& regla, const wchar_t* nombre, std::uint16_t puerto, bool udp,
              bool solo_red_local, bool publicas) {
  CHECK(regla.nombre == nombre);
  CHECK(regla.puerto == puerto);
  CHECK(regla.udp == udp);
  CHECK(regla.solo_red_local == solo_red_local);
  CHECK(regla.publicas == publicas);
}

std::optional<int> opciones(const std::vector<const wchar_t*>& argumentos, bool es_relay) {
  return ventrik::servidor::atender_opciones_de_firewall(static_cast<int>(argumentos.size()), argumentos.data(),
                                                         es_relay);
}

}

TEST_CASE("La cabecera del firewall trae las opciones y las firmas") {
  using namespace ventrik::servidor;
  CHECK(std::wstring(kOpcionFirewall) == L"--firewall");
  CHECK(std::wstring(kOpcionFirewallPublicas) == L"--firewall-publicas");
  CHECK(std::wstring(kOpcionFirewallConPermiso) == L"--firewall-con-permiso");
  static_assert(kPuertoMinimoFirewall == 1024, "kPuertoMinimoFirewall");
  static_assert(kEsperaDelPermiso == 120000, "kEsperaDelPermiso");
  std::uint16_t puerto = 0;
  static_assert(std::is_same<decltype(leer_puerto(L"", puerto)), bool>::value, "leer_puerto");
  static_assert(std::is_same<decltype(este_programa()), std::wstring>::value, "este_programa");
  static_assert(std::is_same<decltype(reglas_de_firewall(std::uint16_t{}, false, false)),
                             std::vector<ReglaDeFirewall>>::value,
                "reglas_de_firewall");
  static_assert(std::is_same<decltype(poner_reglas(std::vector<ReglaDeFirewall>{}, std::wstring{})), bool>::value,
                "poner_reglas");
  static_assert(std::is_same<decltype(reglas_puestas(std::vector<ReglaDeFirewall>{}, std::wstring{})),
                             EstadoDelFirewall>::value,
                "reglas_puestas");
  static_assert(std::is_same<decltype(abrir_en_el_firewall(std::uint16_t{}, false, false)), int>::value,
                "abrir_en_el_firewall");
  static_assert(std::is_same<decltype(atender_opciones_de_firewall(0, nullptr, false)), std::optional<int>>::value,
                "atender_opciones_de_firewall");
  const ReglaDeFirewall regla;
  CHECK(regla.nombre.empty());
  CHECK(regla.puerto == 0);
  CHECK_FALSE(regla.udp);
  CHECK_FALSE(regla.solo_red_local);
  CHECK_FALSE(regla.publicas);
  CHECK(puerto == 0);
}

TEST_CASE("Las reglas del firewall se arman sin aplicarlas") {
  using namespace ventrik::servidor;
  const auto casa = reglas_de_firewall(7700, false, true);
  REQUIRE(casa.size() == 3);
  regla_es(casa[0], L"Ventrik TCP 7700", 7700, false, false, false);
  regla_es(casa[1], L"Ventrik UDP 7700", 7700, true, false, false);
  regla_es(casa[2], L"Ventrik UDP 7701", 7701, true, true, false);
  const auto relay = reglas_de_firewall(40000, true, false);
  REQUIRE(relay.size() == 2);
  regla_es(relay[0], L"Ventrik TCP 40000", 40000, false, false, true);
  regla_es(relay[1], L"Ventrik UDP 40000", 40000, true, false, true);
  const auto publicas_con_red_local = reglas_de_firewall(1024, true, true);
  REQUIRE(publicas_con_red_local.size() == 3);
  regla_es(publicas_con_red_local[2], L"Ventrik UDP 7701", 7701, true, true, false);
  CHECK(reglas_de_firewall(80, false, true).empty());
  CHECK(reglas_de_firewall(1023, true, false).empty());
  CHECK(reglas_de_firewall(0, false, false).empty());
  CHECK(reglas_de_firewall(7701, false, true).empty());
  CHECK(reglas_de_firewall(65535, false, false).size() == 2);

  std::vector<wchar_t> ruta(32768);
  const DWORD largo = GetModuleFileNameW(nullptr, ruta.data(), static_cast<DWORD>(ruta.size()));
  REQUIRE(largo > 0);
  CHECK(este_programa() == std::wstring(ruta.data(), largo));

  CHECK_FALSE(poner_reglas({}, este_programa()));
  CHECK_FALSE(poner_reglas(casa, L""));
  if (!ventrik::es_administrador()) {
    CHECK_FALSE(poner_reglas(reglas_de_firewall(40991, false, false), este_programa()));
  }
}

TEST_CASE("Mirar el firewall no cambia nada y no ve reglas que no estan") {
  using namespace ventrik::servidor;
  CHECK(reglas_puestas({}, este_programa()) == EstadoDelFirewall::no_se_sabe);
  CHECK(reglas_puestas(reglas_de_firewall(7700, false, true), L"") == EstadoDelFirewall::no_se_sabe);
  const std::vector<ReglaDeFirewall> rara{{L"Ventrik prueba que no existe 40993", 40993, false, false, false}};
  const EstadoDelFirewall estado = reglas_puestas(rara, este_programa());
  CHECK(estado != EstadoDelFirewall::puestas);
  CHECK(estado != EstadoDelFirewall::no_se_sabe);
  CHECK(reglas_puestas(rara, este_programa()) == estado);
  const std::vector<ReglaDeFirewall> en_otro{{L"Ventrik UDP 40994", 40994, true, true, true}};
  CHECK(reglas_puestas(en_otro, L"C:\\no\\existe\\ventrik_servidor.exe") != EstadoDelFirewall::puestas);
}

TEST_CASE("Las opciones del firewall leen el puerto y nunca piden permiso con algo raro") {
  using namespace ventrik::servidor;
  std::uint16_t puerto = 0;
  CHECK(leer_puerto(L"7700", puerto));
  CHECK(puerto == 7700);
  CHECK(leer_puerto(L"65535", puerto));
  CHECK(puerto == 65535);
  for (const wchar_t* malo : {L"", L"0", L"01024", L"65536", L"99999", L"abc", L"1e4", L" 4000", L"-5000",
                              L"40000x", L"123456789012345678901234567890"}) {
    puerto = 7;
    CHECK_FALSE(leer_puerto(malo, puerto));
    CHECK(puerto == 7);
  }

  CHECK_FALSE(ventrik::servidor::atender_opciones_de_firewall(3, nullptr, false).has_value());
  CHECK_FALSE(opciones({L"servidor"}, false).has_value());
  CHECK_FALSE(opciones({L"servidor", L"--firewall"}, false).has_value());
  CHECK_FALSE(opciones({L"servidor", L"--local", L"40000"}, false).has_value());
  CHECK_FALSE(opciones({L"servidor", L"--firewall", L"40000", L"--local"}, false).has_value());
  CHECK_FALSE(opciones({L"servidor", L"--firewall-con-permiso", L"40000"}, false).has_value());
  CHECK_FALSE(opciones({L"relay", L"--firewall-publicas", L"40000"}, true).has_value());
  CHECK_FALSE(opciones({L"servidor", L"--Firewall", L"40000"}, false).has_value());

  for (const bool relay : {false, true}) {
    CAPTURE(relay);
    CHECK(opciones({L"x", L"--firewall", L"80"}, relay) == kUsoFirewall);
    CHECK(opciones({L"x", L"--firewall", L"1023"}, relay) == kUsoFirewall);
    CHECK(opciones({L"x", L"--firewall", L"abc"}, relay) == kUsoFirewall);
    CHECK(opciones({L"x", L"--firewall-con-permiso", L"40000", L"2"}, relay) == kUsoFirewall);
    CHECK(opciones({L"x", L"--firewall-con-permiso", L"40000", L""}, relay) == kUsoFirewall);
    CHECK(opciones({L"x", L"--firewall-con-permiso", L"40000", L"01"}, relay) == kUsoFirewall);
    CHECK(opciones({L"x", L"--firewall-con-permiso", L"80", L"1"}, relay) == kUsoFirewall);
    CHECK(opciones({L"x", L"--firewall-con-permiso", L"7701", L"0"}, relay) == kUsoFirewall);
  }
  CHECK(opciones({L"x", L"--firewall-publicas", L"80"}, false) == kUsoFirewall);
  CHECK(abrir_en_el_firewall(80, false, true) == kUsoFirewall);
  CHECK(abrir_en_el_firewall(7701, false, true) == kUsoFirewall);
  if (!ventrik::es_administrador()) {
    CHECK(opciones({L"x", L"--firewall-con-permiso", L"40992", L"0"}, false) == kErrorFirewall);
    CHECK(opciones({L"x", L"--firewall-con-permiso", L"40992", L"1"}, true) == kErrorFirewall);
    CHECK(abrir_en_el_firewall(40992, false, false) == kErrorFirewall);
  }
}
