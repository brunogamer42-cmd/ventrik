#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "common/protocol/hostear.h"

namespace ventrik::servidor {

constexpr wchar_t kOpcionFirewall[] = L"--firewall";
constexpr wchar_t kOpcionFirewallPublicas[] = L"--firewall-publicas";
constexpr wchar_t kOpcionFirewallConPermiso[] = L"--firewall-con-permiso";
constexpr std::uint16_t kPuertoMinimoFirewall = 1024;
constexpr unsigned long kEsperaDelPermiso = 120000;

struct ReglaDeFirewall {
  std::wstring nombre;
  std::uint16_t puerto = 0;
  bool udp = false;
  bool solo_red_local = false;
  bool publicas = false;
};

enum class EstadoDelFirewall { puestas, faltan, apagado, no_se_sabe };
enum class TipoDeRed : std::uint8_t { no_se_sabe, privada, publica };

bool leer_puerto(std::wstring_view texto, std::uint16_t& puerto);
std::wstring este_programa();
std::vector<ReglaDeFirewall> reglas_de_firewall(std::uint16_t puerto, bool publicas, bool con_red_local, bool con_udp = true);
bool poner_reglas(const std::vector<ReglaDeFirewall>& reglas, const std::wstring& programa);
EstadoDelFirewall reglas_puestas(const std::vector<ReglaDeFirewall>& reglas, const std::wstring& programa);
TipoDeRed tipo_de_red_de(long perfiles);
TipoDeRed tipo_de_red();
int abrir_en_el_firewall(std::uint16_t puerto, bool publicas, bool con_red_local, bool con_udp = true);
std::optional<int> atender_opciones_de_firewall(int cantidad, const wchar_t* const* argumentos, bool es_relay,
                                                bool con_udp = true);

}
