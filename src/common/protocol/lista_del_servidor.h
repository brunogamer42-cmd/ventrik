#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "common/cifrado/huella.h"
#include "common/protocol/bytes.h"
#include "common/protocol/caminos.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_config.h"
#include "common/protocol/mensajes.h"

namespace ventrik::protocolo {

constexpr char kEnlaceDirectorioOficial[] =
    "ventrik://directorio/AEARWADWMVXHI4TJNMWW6ZTJMNUWC3BOMR2WG23ENZZS433SM4LB4WC75WMFATEML6YGG3ZZRWINE5YRL6RRTTJXYBHZC55NKGBGHNGW";
constexpr std::size_t kMaximoEstadosDeLista = kMaximoDirectoriosAgregados + 1;

enum class EstadoDeLista : std::uint8_t {
  esperando = 1,
  anotando = 2,
  pendiente = 3,
  listado = 4,
  negado = 5,
  sin_respuesta = 6,
  esperando_relay = 7,
  dificultad_alta = 8,
  nombre_de_fabrica = 9,
  huella_distinta = 10,
  version_vieja = 11,
  ficha_invalida = 12,
};
constexpr std::uint8_t kUltimoEstadoDeLista = 12;

struct EstadoEnDirectorio {
  cifrado::Huella::Bytes huella{};
  EstadoDeLista estado = EstadoDeLista::esperando;
  std::optional<MotivoDirectorio> motivo;
  std::uint32_t segundos = 0;
};

struct PedirConfigDeLista {
  static constexpr TipoMensaje kTipo = TipoMensaje::pedir_config_de_lista;
};

struct CambiarConfigDeLista {
  static constexpr TipoMensaje kTipo = TipoMensaje::cambiar_config_de_lista;
  ConfigDeLista config;
};

struct ConfigDeListaDelServidor {
  static constexpr TipoMensaje kTipo = TipoMensaje::config_de_lista;
  ConfigDeLista config;
  std::vector<EstadoEnDirectorio> estados;
};

inline bool relay_en_uso(const ConfigDeRed& config) { return config.usar_relay && !config.relays.empty(); }

std::optional<RelayConocido> directorio_oficial();
void ocultar_directorio_oficial();

void escribir(Escritor& escritor, const PedirConfigDeLista& mensaje);
void leer(Lector& lector, PedirConfigDeLista& mensaje);
void escribir(Escritor& escritor, const CambiarConfigDeLista& mensaje);
void leer(Lector& lector, CambiarConfigDeLista& mensaje);
void escribir(Escritor& escritor, const ConfigDeListaDelServidor& mensaje);
void leer(Lector& lector, ConfigDeListaDelServidor& mensaje);
}
