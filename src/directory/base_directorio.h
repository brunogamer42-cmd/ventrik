#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include <gsl/gsl>

#include "common/cifrado/huella.h"
#include "common/protocol/directorio_reportes.h"

struct sqlite3;

namespace ventrik::directorio {
constexpr int kVersionBaseDirectorio = 1;
constexpr std::size_t kMaximoReportes = 10000;
constexpr std::uint64_t kMaximoBytesDeReportes = 52428800;
constexpr std::size_t kMaximoNombresConocidos = 10000;
constexpr std::uint64_t kMsNombreConocido = 2592000000;

enum class VeredictoDeNombre { libre, mismo, imita_a_otro, gana_al_imitador, error };

struct NombreConocido {
  std::string nombre;
  cifrado::Huella::Bytes huella{};
};

using SecretoDeReporte = std::array<std::uint8_t, protocolo::kBytesSecretoDeReporte>;

struct ReporteDelBuzon {
  SecretoDeReporte secreto{};
  std::uint8_t tipo = 0;
  std::string version;
  std::uint8_t compilacion = 0;
  bool cierre = false;
  std::uint64_t recibido = 0;
  std::string texto;
  std::string tecnicos;
  std::string contacto;
  std::uint64_t tamano = 0;
};

struct FilaDeReporte {
  std::uint32_t numero = 0;
  std::uint8_t estado = 0;
  std::uint64_t cambiado = 0;
  bool danada = false;
  ReporteDelBuzon reporte;
};

enum class AlGuardar : std::uint8_t { guardado, ya_estaba, lleno, fallo };

struct ResultadoDeGuardar {
  AlGuardar como = AlGuardar::fallo;
  std::uint32_t numero = 0;
};

class BaseDirectorio {
 public:
  static std::unique_ptr<BaseDirectorio> abrir(const std::wstring& archivo);
  ~BaseDirectorio();
  BaseDirectorio(const BaseDirectorio&) = delete;
  BaseDirectorio& operator=(const BaseDirectorio&) = delete;

  int version();
  VeredictoDeNombre revisar_nombre(std::string_view nombre, const cifrado::Huella::Bytes& huella, std::uint64_t ahora_ms);
  bool anotar_nombres(gsl::span<const NombreConocido> nombres, std::uint64_t ahora_ms);
  std::size_t borrar_nombres_viejos(std::uint64_t ahora_ms);
  std::optional<std::uint32_t> buscar_reporte(const SecretoDeReporte& secreto);
  ResultadoDeGuardar guardar_reporte(const ReporteDelBuzon& reporte);
  std::vector<protocolo::EstadoDeUnReporte> estados_de_reportes(gsl::span<const SecretoDeReporte> secretos);
  std::size_t reportes_abiertos();
  std::vector<FilaDeReporte> ultimos_abiertos(std::size_t tope);
  std::optional<FilaDeReporte> reporte(std::uint32_t numero);
  std::size_t marcar_reportes(std::uint32_t desde, std::uint32_t hasta, protocolo::EstadoDeReporte estado,
                              std::uint64_t ahora_ms);

 private:
  struct Llave {
    explicit Llave() = default;
  };

 public:
  BaseDirectorio(Llave, sqlite3* base);

 private:
  sqlite3* base_;
};
}
