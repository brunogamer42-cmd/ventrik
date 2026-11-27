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

#include "common/antivirus/caja.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/transferencias.h"
#include "textos_generados.h"

namespace ventrik::antivirus {
constexpr std::size_t kMaximoFirma = 128;
constexpr std::size_t kBytesCabeceraCvd = 512;
constexpr std::uint64_t kMaximoBytesBase = 512ull * 1024 * 1024;
constexpr std::size_t kBytesParaBuscarLaBase = 1024 * 1024;
constexpr std::uint64_t kMemoriaLibreParaAnalizar = 1536ull * 1024 * 1024;
constexpr std::uint64_t kTechoDeMemoria = 2048ull * 1024 * 1024;
constexpr std::uint32_t kMinimoDeFirmas = 2000000;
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

using Trabados = std::vector<Manija>;

Problema trabar_programas(const Programas& programas, Trabados& trabados);

std::wstring ruta_en_ascii(const std::wstring& ruta);

constexpr std::size_t kTechoDeEntradasAlVaciar = 5000;

std::wstring con_prefijo_largo(const std::wstring& ruta);

bool vaciar_arbol(const std::wstring& carpeta, std::size_t techo = kTechoDeEntradasAlVaciar);

void devolver_a_la_caja(const std::wstring& raiz, const std::wstring& ruta);

struct CabeceraCvd {
  std::uint32_t version = 0;
  std::uint32_t firmas = 0;
  std::uint32_t nivel = 0;
  std::uint64_t fecha_s = 0;
  std::array<std::uint8_t, 16> md5{};
  std::string firma;
};

std::optional<CabeceraCvd> leer_cabecera_cvd(gsl::span<const std::uint8_t> cabecera);

std::optional<CabeceraCvd> leer_cabecera_de_archivo(const std::wstring& ruta);

const wchar_t* nombre_de_base(protocolo::BaseDeVirus cual);

bool firma_de_cvd_valida(std::string_view firma, const std::array<std::uint8_t, 16>& md5);

struct InfoDelCvd {
  std::string nombre;
  std::string primera_linea;
};

std::optional<InfoDelCvd> base_dentro_del_cvd(gsl::span<const std::uint8_t> comprimido);

bool cvd_es_oficial(const CabeceraCvd& cabecera, const std::array<std::uint8_t, 16>& md5_del_resto,
                    gsl::span<const std::uint8_t> inicio_del_resto, protocolo::BaseDeVirus cual);

std::optional<CabeceraCvd> verificar_cvd(gsl::span<const std::uint8_t> contenido, protocolo::BaseDeVirus cual);

std::optional<CabeceraCvd> verificar_cvd_de_archivo(const std::wstring& ruta, protocolo::BaseDeVirus cual,
                                                    const std::function<bool()>& cortar = {});

bool se_puede_instalar(const CabeceraCvd& nueva, const std::optional<CabeceraCvd>& instalada, protocolo::BaseDeVirus cual,
                       std::uint64_t ahora_s);

Problema trabar_base(const std::wstring& carpeta_base, std::uint64_t ahora_ms, Trabados& trabados,
                     std::uint64_t& fecha_ms);

struct ArchivoDeBase {
  std::wstring ruta;
  std::uint64_t tamano = 0;
  CabeceraCvd cabecera;
};

std::optional<ArchivoDeBase> base_para_dar(const std::wstring& carpeta_base, protocolo::BaseDeVirus cual,
                                           std::uint32_t version_que_tengo);

class CandadoDeLaBase {
 public:
  explicit CandadoDeLaBase(std::chrono::milliseconds espera, const std::function<bool()>& cortar = {});
  ~CandadoDeLaBase();
  CandadoDeLaBase(const CandadoDeLaBase&) = delete;
  CandadoDeLaBase& operator=(const CandadoDeLaBase&) = delete;

  bool tomado() const;

 private:
  void* mutex_ = nullptr;
  bool tomado_ = false;
};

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

struct SalidaDeFreshclam {
  std::uint32_t errores = 0;
  bool enfriamiento = false;
  bool vieja = false;
  std::string primer_error;
};

std::optional<SalidaDeFreshclam> leer_salida_de_freshclam(std::string_view salida);

std::vector<std::wstring> argumentos_de_clamscan(const std::wstring& base, const std::wstring& temporal,
                                                 const std::wstring& lista, std::chrono::milliseconds por_archivo,
                                                 bool solo_oficial);

struct Entorno {
  std::function<std::uint64_t()> memoria_libre;
  std::function<unsigned()> nucleos;
  std::function<bool()> alguien_en_la_voz;
  std::function<std::uint64_t()> ahora_ms;
  std::function<std::uint64_t()> memoria_total;
  std::function<std::uint64_t(const std::wstring&)> espacio_libre;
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
  std::uint64_t techo_de_memoria = kTechoDeMemoria;
  std::uint32_t minimo_firmas = kMinimoDeFirmas;
  std::string motor_esperado;
  bool solo_base_oficial = true;
  std::function<bool()> cortar;
  std::function<std::uint64_t()> ahora_ms;
};

class Antivirus {
 public:
  virtual ~Antivirus() = default;
  virtual Problema analizar(const std::vector<ArchivoAAnalizar>& tanda, std::vector<Resultado>& resultados) = 0;
  virtual protocolo::EstadoAntivirus estado() = 0;
  virtual std::uint64_t fecha_de_la_base_ms() = 0;
};

bool es_el_programa_de_pruebas();

Opciones con_lo_de_fabrica(Opciones opciones);

std::unique_ptr<Antivirus> clamav(Opciones opciones, Entorno entorno);

enum class Actualizacion : std::uint8_t { al_dia, actualizada, fallo, sin_caja, base_mala };

struct InformeDeActualizacion {
  bool vieja = false;
  std::string error;
  std::string versiones;
  std::string salida;
};

Actualizacion actualizar_base(const Opciones& opciones, InformeDeActualizacion* informe = nullptr);

bool instalar_base(const std::wstring& carpeta_base, protocolo::BaseDeVirus cual,
                   gsl::span<const std::uint8_t> contenido, std::uint64_t ahora_ms,
                   const std::function<bool()>& cortar = {});

Clave clave_de_problema(Problema problema);

}
