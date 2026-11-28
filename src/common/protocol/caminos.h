#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "common/cifrado/huella.h"
#include "common/cifrado/secreto.h"
#include "common/protocol/bytes.h"
#include "common/red/red.h"

namespace ventrik::protocolo {
constexpr std::size_t kBytesSecretoInvitacion = 16;
constexpr std::size_t kLetrasCodigoCorto = 8;
constexpr std::size_t kBytesNumeroDePrueba = 32;
using SecretoInvitacion = std::array<std::uint8_t, kBytesSecretoInvitacion>;
using CodigoCorto = std::array<std::uint8_t, kLetrasCodigoCorto>;
using NumeroDePrueba = std::array<std::uint8_t, kBytesNumeroDePrueba>;

constexpr std::size_t kMaximoCaminosDirectos = 4;
constexpr std::size_t kMaximoBytesNombreDeHost = 253;
constexpr std::size_t kMaximoRelays = 8;
constexpr std::size_t kMaximoBytesNombreRelay = 64;
constexpr std::size_t kMaximoBytesPlaca = 64;
constexpr std::size_t kMaximoLargoDeEnlace = 1024;
constexpr std::uint8_t kVersionDeEnlace = 1;

enum class TipoDeCamino : std::uint8_t { nombre = 1, ipv4 = 4, ipv6 = 6 };

struct Camino {
  TipoDeCamino tipo = TipoDeCamino::ipv4;
  red::Direccion direccion;
  std::string nombre;
};

struct RelayConocido {
  std::string nombre;
  Camino camino;
  cifrado::Huella::Bytes huella{};
};

struct Caminos {
  std::vector<Camino> directos;
  std::optional<RelayConocido> relay;
};

struct ConfigDeRed {
  std::uint16_t puerto = red::kPuertoPredeterminado;
  std::string placa;
  bool upnp = false;
  bool usar_relay = false;
  bool ocultar_ip = false;
  std::vector<RelayConocido> relays;
  bool aparecer_en_red_local = true;
  bool abrir_en_redes_publicas = false;
  bool solo_con_invitacion = false;
};

struct EnlaceDeInvitacion {
  ~EnlaceDeInvitacion() { cifrado::borrar(secreto); }
  SecretoInvitacion secreto{};
  cifrado::Huella::Bytes huella{};
  Caminos caminos;
};

struct EnlaceDeRelay {
  Camino camino;
  cifrado::Huella::Bytes huella{};
};

struct EnlaceCorto {
  CodigoCorto codigo{};
};

struct EnlaceDeDirectorio {
  Camino camino;
  cifrado::Huella::Bytes huella{};
};

using Enlace = std::variant<EnlaceDeInvitacion, EnlaceDeRelay, EnlaceCorto, EnlaceDeDirectorio>;

struct ReglasDeEnlace {
  std::vector<red::Subred> redes;
  bool permitir_esta_pc = false;
};

void escribir_direccion(Escritor& escritor, const red::Direccion& direccion);
void leer_direccion(Lector& lector, red::Direccion& direccion);
void escribir_camino(Escritor& escritor, const Camino& camino);
void leer_camino(Lector& lector, Camino& camino);
void escribir_relay(Escritor& escritor, const RelayConocido& relay);
void leer_relay(Lector& lector, RelayConocido& relay);
void escribir_caminos(Escritor& escritor, const Caminos& caminos);
void leer_caminos(Lector& lector, Caminos& caminos);
void escribir_config_de_red(Escritor& escritor, const ConfigDeRed& config);
void leer_config_de_red(Lector& lector, ConfigDeRed& config);

bool es_nombre_de_host_valido(std::string_view nombre);
bool es_config_de_red_valida(const ConfigDeRed& config);
bool es_direccion_aceptable(const red::Direccion& direccion, const ReglasDeEnlace& reglas);

std::string codigo_a_texto(const CodigoCorto& codigo);
std::optional<CodigoCorto> leer_codigo_corto(std::string_view texto);
std::string armar_enlace(const EnlaceDeInvitacion& enlace);
std::string armar_enlace(const EnlaceDeRelay& enlace);
std::string armar_enlace(const EnlaceCorto& enlace);
std::string armar_enlace(const EnlaceDeDirectorio& enlace);
std::optional<Enlace> leer_enlace(std::string_view texto, const ReglasDeEnlace& reglas);
std::vector<red::Direccion> direcciones_para_invitar(const std::vector<red::Placa>& placas, std::uint16_t puerto);

}
