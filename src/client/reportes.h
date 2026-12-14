#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "client/guardados.h"
#include "client/registro_del_programa.h"
#include "client/reportes_guardados.h"
#include "common/protocol/caminos.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_reportes.h"
#include "common/textos.h"

namespace ventrik::cliente {

enum class Frecuencia : std::uint8_t { siempre, a_veces, una_vez };

constexpr std::size_t kMaximoQuePaso = 3000;
constexpr std::size_t kMaximoHaciendo = 300;
constexpr std::size_t kMaximoPalabrasPrivadas = 256;
constexpr std::size_t kMinimoPalabraPrivada = 3;
constexpr std::chrono::seconds kPrimerEnvio{30};
constexpr std::uint8_t kIntentosRechazado = 255;

using Secreto = std::array<std::uint8_t, protocolo::kBytesSecretoDeReporte>;

struct FormularioDeReporte {
  protocolo::TipoDeReporte tipo = protocolo::TipoDeReporte::algo_anda_mal;
  std::string que_paso;
  std::string haciendo;
  Frecuencia frecuencia = Frecuencia::a_veces;
  bool datos = true;
  bool despues_de_un_cierre = false;
  std::string contacto;
};

std::string limpiar_linea(std::string_view linea, const std::vector<std::string>& privadas);
std::string tapar_enlaces_y_correos(std::string_view texto);
std::string tapar_ipv6(std::string_view texto);
std::string tapar_ipv4(std::string_view texto);
std::vector<std::string> palabras_privadas(const Guardados& guardados);
std::string registro_para_reporte(const std::vector<EventoAnotado>& anteriores,
                                  const std::vector<EventoAnotado>& actuales, Idioma idioma,
                                  const std::vector<std::string>& privadas);

std::string sacar_invisibles(std::string_view texto, bool con_saltos, std::size_t maximo);
std::string texto_del_reporte(const FormularioDeReporte& formulario, Idioma idioma);
std::optional<protocolo::DirectorioMandarReporte> armar_reporte(const FormularioDeReporte& formulario,
                                                                const protocolo::DatosTecnicos& datos,
                                                                Idioma idioma, const Secreto& secreto);
std::optional<ReporteGuardado> guardar_como_pendiente(const protocolo::DirectorioMandarReporte& reporte,
                                                      std::uint64_t ahora_ms);
std::string vista_previa(const protocolo::DirectorioMandarReporte& reporte, Idioma idioma);
std::string texto_para_github(const protocolo::DirectorioMandarReporte& reporte, Idioma idioma);

protocolo::DatosTecnicos datos_tecnicos(std::string registro);
std::optional<protocolo::RelayConocido> buzon_de_reportes(const std::vector<protocolo::RelayConocido>& directorios);
std::chrono::minutes espera_de_reporte(std::uint8_t fallas);

enum class ResultadoDelBuzon : std::uint8_t { listo, sin_buzon, demasiado_rapido, lleno, dificil, rechazado, cortado };

struct FinDelBuzon {
  ResultadoDelBuzon resultado = ResultadoDelBuzon::cortado;
  std::uint32_t numero = 0;
  std::vector<protocolo::EstadoDeUnReporte> estados;
  std::uint32_t segundos = 0;
};

struct PlanDeEnvios {
  std::uint8_t fallas = 0;
  std::chrono::steady_clock::time_point proximo{};
};

std::optional<std::size_t> que_mandar(const std::vector<ReporteGuardado>& reportes, const PlanDeEnvios& plan,
                                      std::chrono::steady_clock::time_point ahora);
bool despues_de_mandar(std::vector<ReporteGuardado>& reportes, std::size_t cual, const FinDelBuzon& fin,
                       PlanDeEnvios& plan, std::chrono::steady_clock::time_point ahora);
std::vector<Secreto> secretos_enviados(const std::vector<ReporteGuardado>& reportes);
void aplicar_estados(std::vector<ReporteGuardado>& reportes,
                     const std::vector<protocolo::EstadoDeUnReporte>& estados);

}
