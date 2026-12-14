#include <ostream>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include <doctest/doctest.h>

#include "client/reportes.h"

using ventrik::cliente::Frecuencia;
using ventrik::cliente::ResultadoDelBuzon;

static_assert(std::is_same_v<std::underlying_type_t<Frecuencia>, std::uint8_t>);
static_assert(static_cast<int>(Frecuencia::siempre) == 0);
static_assert(static_cast<int>(Frecuencia::a_veces) == 1);
static_assert(static_cast<int>(Frecuencia::una_vez) == 2);
static_assert(std::is_same_v<std::underlying_type_t<ResultadoDelBuzon>, std::uint8_t>);
static_assert(static_cast<int>(ResultadoDelBuzon::listo) == 0);
static_assert(static_cast<int>(ResultadoDelBuzon::sin_buzon) == 1);
static_assert(static_cast<int>(ResultadoDelBuzon::demasiado_rapido) == 2);
static_assert(static_cast<int>(ResultadoDelBuzon::lleno) == 3);
static_assert(static_cast<int>(ResultadoDelBuzon::dificil) == 4);
static_assert(static_cast<int>(ResultadoDelBuzon::rechazado) == 5);
static_assert(static_cast<int>(ResultadoDelBuzon::cortado) == 6);
static_assert(ventrik::cliente::kMaximoQuePaso == 3000);
static_assert(ventrik::cliente::kMaximoHaciendo == 300);
static_assert(ventrik::cliente::kMaximoPalabrasPrivadas == 256);
static_assert(ventrik::cliente::kMinimoPalabraPrivada == 3);
static_assert(ventrik::cliente::kPrimerEnvio == std::chrono::seconds(30));
static_assert(ventrik::cliente::kIntentosRechazado == 255);
static_assert(std::is_same_v<ventrik::cliente::Secreto, std::array<std::uint8_t, 32>>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::limpiar_linea),
                             std::string (*)(std::string_view, const std::vector<std::string>&)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::palabras_privadas),
                             std::vector<std::string> (*)(const ventrik::cliente::Guardados&)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::sacar_invisibles),
                             std::string (*)(std::string_view, bool, std::size_t)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::datos_tecnicos),
                             ventrik::protocolo::DatosTecnicos (*)(std::string)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::buzon_de_reportes),
                             std::optional<ventrik::protocolo::RelayConocido> (*)(
                                 const std::vector<ventrik::protocolo::RelayConocido>&)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::espera_de_reporte),
                             std::chrono::minutes (*)(std::uint8_t)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::que_mandar),
                             std::optional<std::size_t> (*)(const std::vector<ventrik::cliente::ReporteGuardado>&,
                                                            const ventrik::cliente::PlanDeEnvios&,
                                                            std::chrono::steady_clock::time_point)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::secretos_enviados),
                             std::vector<ventrik::cliente::Secreto> (*)(
                                 const std::vector<ventrik::cliente::ReporteGuardado>&)>);

TEST_CASE("CabeceraReportes") {
  const ventrik::cliente::FormularioDeReporte formulario;
  CHECK(formulario.tipo == ventrik::protocolo::TipoDeReporte::algo_anda_mal);
  CHECK(formulario.que_paso.empty());
  CHECK(formulario.haciendo.empty());
  CHECK(formulario.frecuencia == Frecuencia::a_veces);
  CHECK(formulario.datos);
  CHECK_FALSE(formulario.despues_de_un_cierre);
  CHECK(formulario.contacto.empty());

  const ventrik::cliente::FinDelBuzon fin;
  CHECK(fin.resultado == ResultadoDelBuzon::cortado);
  CHECK(fin.numero == 0);
  CHECK(fin.estados.empty());
  CHECK(fin.segundos == 0);

  const ventrik::cliente::PlanDeEnvios plan;
  CHECK(plan.fallas == 0);
  CHECK(plan.proximo == std::chrono::steady_clock::time_point{});
}
