#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "common/protocol/bytes.h"
#include "common/protocol/directorio.h"
#include "common/protocol/mensajes.h"
#include "common/version.h"

namespace ventrik::protocolo {
struct DatosTecnicos {
  VersionPrograma version;
  Compilacion compilacion = Compilacion::moderna;
  std::string windows;
  std::string procesador;
  std::uint32_t memoria_mb = 0;
  std::string registro;
};

struct DirectorioMandarReporte {
  static constexpr TipoMensaje kTipo = TipoMensaje::directorio_mandar_reporte;
  std::array<std::uint8_t, kBytesSecretoDeReporte> secreto{};
  std::uint64_t prueba_de_trabajo = 0;
  TipoDeReporte tipo = TipoDeReporte::algo_anda_mal;
  bool despues_de_un_cierre = false;
  std::string texto;
  std::optional<DatosTecnicos> datos;
  std::string contacto;
};

struct DirectorioReporteRecibido {
  static constexpr TipoMensaje kTipo = TipoMensaje::directorio_reporte_recibido;
  std::uint32_t numero = 0;
};

struct DirectorioConsultarReportes {
  static constexpr TipoMensaje kTipo = TipoMensaje::directorio_consultar_reportes;
  std::vector<std::array<std::uint8_t, kBytesSecretoDeReporte>> secretos;
};

struct EstadoDeUnReporte {
  std::uint32_t numero = 0;
  std::uint8_t tipo = 0;
  EstadoDeReporte estado = EstadoDeReporte::desconocido;
};

inline std::string nombre_de_reporte(std::uint32_t numero) {
  const std::string cifras = std::to_string(numero);
  return "R-" + std::string(cifras.size() < 4 ? 4 - cifras.size() : 0, '0') + cifras;
}

struct DirectorioEstadoDeReportes {
  static constexpr TipoMensaje kTipo = TipoMensaje::directorio_estado_de_reportes;
  std::vector<EstadoDeUnReporte> reportes;
};

#define VENTRIK_MENSAJE(Tipo)                             \
  void escribir(Escritor& escritor, const Tipo& mensaje); \
  void leer(Lector& lector, Tipo& mensaje);

VENTRIK_MENSAJE(DirectorioMandarReporte)
VENTRIK_MENSAJE(DirectorioReporteRecibido)
VENTRIK_MENSAJE(DirectorioConsultarReportes)
VENTRIK_MENSAJE(DirectorioEstadoDeReportes)

#undef VENTRIK_MENSAJE
}
