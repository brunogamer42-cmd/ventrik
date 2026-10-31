#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <gsl/gsl>

#include "common/protocol/pedidos.h"
#include "common/protocol/transferencias.h"

namespace ventrik::antivirus {
constexpr std::size_t kMaximoFirma = 128;
constexpr std::size_t kBytesCabeceraCvd = 512;
constexpr std::uint64_t kMaximoBytesBase = 512ull * 1024 * 1024;
constexpr std::uint64_t kMemoriaLibreParaAnalizar = 1536ull * 1024 * 1024;
constexpr std::uint32_t kCargasDeLaBasePorHora = 12;
constexpr std::uint32_t kDiasBaseVieja = 7;
constexpr std::uint32_t kDiasBaseVencida = 30;
constexpr wchar_t kCarpetaClamav[] = L"clamav";
constexpr wchar_t kCarpeta7zip[] = L"7zip";

enum class Conclusion : std::uint8_t { limpio, virus, no_se_pudo, bloqueado_por_windows };

struct ArchivoAAnalizar {
  std::wstring ruta;
  std::uint64_t tamano = 0;
};

struct Resultado {
  Conclusion conclusion = Conclusion::no_se_pudo;
  std::string firma;
};

enum class Problema : std::uint8_t {
  ninguno,
  falta,
  huella_distinta,
  sobra_archivo,
  sin_base,
  base_vencida,
  sin_memoria,
  un_nucleo_en_voz,
  sin_caja,
  fallo
};

struct HuellaFija {
  const wchar_t* nombre;
  std::array<std::uint8_t, 32> sha256;
};

struct Programas {
  std::wstring carpeta;
  gsl::span<const HuellaFija> huellas;
};

gsl::span<const HuellaFija> huellas_de_clamav();
gsl::span<const HuellaFija> huellas_de_7zip();
std::string_view version_de_clamav();

std::wstring carpeta_de_programas(const wchar_t* subcarpeta);
std::wstring carpeta_base_de_la_pc();

Problema comprobar_programas(const Programas& programas);

struct CabeceraCvd {
  std::uint32_t version = 0;
  std::uint32_t firmas = 0;
  std::uint32_t nivel = 0;
  std::uint64_t fecha_s = 0;
};

std::optional<CabeceraCvd> leer_cabecera_cvd(gsl::span<const std::uint8_t> cabecera);

const wchar_t* nombre_de_base(protocolo::BaseDeVirus cual);

struct ResumenDeClamscan {
  std::uint32_t archivos = 0;
  std::uint32_t firmas = 0;
  std::string motor;
};

struct SalidaDeClamscan {
  std::vector<Resultado> resultados;
  ResumenDeClamscan resumen;
};

std::optional<SalidaDeClamscan> leer_salida_de_clamscan(std::string_view salida,
                                                        const std::vector<std::wstring>& rutas);

struct Entorno {
  std::function<std::uint64_t()> memoria_libre;
  std::function<unsigned()> nucleos;
  std::function<bool()> alguien_en_la_voz;
  std::function<std::uint64_t()> ahora_ms;
};

Entorno entorno_de_la_pc(std::function<bool()> alguien_en_la_voz);

struct Opciones {
  Programas clamav;
  std::wstring carpeta_base;
  std::wstring carpeta_trabajo;
  std::chrono::milliseconds tiempo_de_carga{180000};
  std::chrono::milliseconds tiempo_por_mib{2000};
  std::chrono::minutes espera_por_memoria{10};
  std::chrono::minutes espera_por_voz{60};
};

class Antivirus {
 public:
  virtual ~Antivirus() = default;
  virtual Problema analizar(const std::vector<ArchivoAAnalizar>& tanda, std::vector<Resultado>& resultados) = 0;
  virtual protocolo::EstadoAntivirus estado() = 0;
  virtual std::uint64_t fecha_de_la_base_ms() = 0;
};

std::unique_ptr<Antivirus> clamav(Opciones opciones, Entorno entorno);

enum class Actualizacion : std::uint8_t { al_dia, actualizada, fallo, sin_caja, base_mala };

Actualizacion actualizar_base(const Opciones& opciones);

bool instalar_base(const std::wstring& carpeta_base, protocolo::BaseDeVirus cual,
                   gsl::span<const std::uint8_t> contenido, std::uint64_t ahora_ms);

}
