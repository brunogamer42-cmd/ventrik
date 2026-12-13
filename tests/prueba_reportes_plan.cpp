#include <ostream>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include <doctest/doctest.h>

#include "client/reportes.h"

using ventrik::cliente::EstadoLocalDeReporte;
using ventrik::cliente::FinDelBuzon;
using ventrik::cliente::PlanDeEnvios;
using ventrik::cliente::ReporteGuardado;
using ventrik::cliente::ResultadoDelBuzon;
using ventrik::cliente::aplicar_estados;
using ventrik::cliente::despues_de_mandar;
using ventrik::cliente::espera_de_reporte;
using ventrik::cliente::kIntentosRechazado;
using ventrik::cliente::que_mandar;
using ventrik::cliente::secretos_enviados;
using ventrik::protocolo::EstadoDeReporte;
using ventrik::protocolo::EstadoDeUnReporte;

namespace {
using Reloj = std::chrono::steady_clock;
using Reportes = std::vector<ReporteGuardado>;

const Reloj::time_point kAhora = Reloj::time_point{} + std::chrono::hours(10);

ReporteGuardado pendiente(std::uint64_t creado_ms, std::uint8_t marca = 0) {
  ReporteGuardado reporte;
  reporte.creado_ms = creado_ms;
  reporte.secreto[0] = marca;
  return reporte;
}

ReporteGuardado enviado(std::uint32_t numero, std::uint8_t marca = 0) {
  ReporteGuardado reporte = pendiente(1, marca);
  reporte.estado = EstadoLocalDeReporte::enviado;
  reporte.numero = numero;
  reporte.ultimo_estado = EstadoDeReporte::nuevo;
  return reporte;
}

FinDelBuzon fin_de(ResultadoDelBuzon resultado, std::uint32_t segundos = 0, std::uint32_t numero = 0) {
  FinDelBuzon fin;
  fin.resultado = resultado;
  fin.segundos = segundos;
  fin.numero = numero;
  return fin;
}
}  // namespace

TEST_CASE("EsperasCrecenHastaDoceHoras") {
  CHECK(espera_de_reporte(0) == std::chrono::minutes(0));
  CHECK(espera_de_reporte(1) == std::chrono::minutes(30));
  CHECK(espera_de_reporte(2) == std::chrono::minutes(60));
  CHECK(espera_de_reporte(3) == std::chrono::minutes(120));
  CHECK(espera_de_reporte(4) == std::chrono::minutes(240));
  CHECK(espera_de_reporte(5) == std::chrono::minutes(480));
  CHECK(espera_de_reporte(6) == std::chrono::minutes(720));
  CHECK(espera_de_reporte(7) == std::chrono::minutes(720));
  CHECK(espera_de_reporte(255) == std::chrono::minutes(720));
}

TEST_CASE("QueMandarRespetaElPlan") {
  CHECK_FALSE(que_mandar(Reportes(), PlanDeEnvios(), kAhora).has_value());
  const Reportes reportes = {pendiente(5)};
  CHECK(que_mandar(reportes, PlanDeEnvios(), kAhora) == std::optional<std::size_t>(0));
  PlanDeEnvios plan;
  plan.proximo = kAhora + std::chrono::minutes(1);
  CHECK_FALSE(que_mandar(reportes, plan, kAhora).has_value());
  CHECK_FALSE(que_mandar(reportes, plan, kAhora + std::chrono::seconds(59)).has_value());
  CHECK(que_mandar(reportes, plan, kAhora + std::chrono::minutes(1)) == std::optional<std::size_t>(0));
  CHECK_FALSE(que_mandar(Reportes{enviado(3)}, PlanDeEnvios(), kAhora).has_value());
}

TEST_CASE("ElMasViejoPrimero") {
  Reportes reportes = {pendiente(300), pendiente(100), pendiente(200)};
  CHECK(que_mandar(reportes, PlanDeEnvios(), kAhora) == std::optional<std::size_t>(1));
  reportes.push_back(enviado(9));
  reportes.back().creado_ms = 1;
  CHECK(que_mandar(reportes, PlanDeEnvios(), kAhora) == std::optional<std::size_t>(1));
  reportes = {pendiente(50), pendiente(50)};
  CHECK(que_mandar(reportes, PlanDeEnvios(), kAhora) == std::optional<std::size_t>(0));
}

TEST_CASE("ListoPasaAEnviado") {
  Reportes reportes = {pendiente(1)};
  PlanDeEnvios plan;
  plan.fallas = 3;
  plan.proximo = kAhora - std::chrono::minutes(5);
  CHECK(despues_de_mandar(reportes, 0, fin_de(ResultadoDelBuzon::listo, 0, 7), plan, kAhora));
  CHECK(reportes[0].estado == EstadoLocalDeReporte::enviado);
  CHECK(reportes[0].numero == 7);
  CHECK(reportes[0].ultimo_estado == EstadoDeReporte::nuevo);
  CHECK(reportes[0].intentos == 1);
  CHECK(plan.fallas == 0);
  CHECK(plan.proximo == kAhora);

  Reportes sin_numero = {pendiente(1)};
  PlanDeEnvios otro;
  CHECK(despues_de_mandar(sin_numero, 0, fin_de(ResultadoDelBuzon::listo), otro, kAhora));
  CHECK(sin_numero[0].estado == EstadoLocalDeReporte::pendiente);
  CHECK(otro.fallas == 1);
  CHECK_FALSE(despues_de_mandar(sin_numero, 5, fin_de(ResultadoDelBuzon::listo, 0, 1), otro, kAhora));
  CHECK_FALSE(despues_de_mandar(reportes, 0, fin_de(ResultadoDelBuzon::cortado), plan, kAhora));
}

TEST_CASE("SinBuzonEspacia") {
  Reportes reportes = {pendiente(1)};
  PlanDeEnvios plan;
  CHECK(despues_de_mandar(reportes, 0, fin_de(ResultadoDelBuzon::sin_buzon), plan, kAhora));
  CHECK(plan.fallas == 1);
  CHECK(plan.proximo == kAhora + std::chrono::minutes(30));
  CHECK_FALSE(que_mandar(reportes, plan, kAhora + std::chrono::minutes(29)).has_value());
  CHECK(que_mandar(reportes, plan, kAhora + std::chrono::minutes(30)).has_value());
  CHECK(despues_de_mandar(reportes, 0, fin_de(ResultadoDelBuzon::dificil), plan, kAhora));
  CHECK(plan.fallas == 2);
  CHECK(plan.proximo == kAhora + std::chrono::minutes(60));
  CHECK(despues_de_mandar(reportes, 0, fin_de(ResultadoDelBuzon::cortado), plan, kAhora));
  CHECK(plan.proximo == kAhora + std::chrono::minutes(120));
  CHECK(reportes[0].intentos == 3);
}

TEST_CASE("DemasiadoRapidoUsaLosSegundos") {
  Reportes reportes = {pendiente(1)};
  PlanDeEnvios plan;
  CHECK(despues_de_mandar(reportes, 0, fin_de(ResultadoDelBuzon::demasiado_rapido, 3600), plan, kAhora));
  CHECK(plan.fallas == 1);
  CHECK(plan.proximo == kAhora + std::chrono::seconds(3600));
  PlanDeEnvios corto;
  CHECK(despues_de_mandar(reportes, 0, fin_de(ResultadoDelBuzon::lleno, 10), corto, kAhora));
  CHECK(corto.proximo == kAhora + std::chrono::minutes(30));
  CHECK(reportes[0].estado == EstadoLocalDeReporte::pendiente);
}

TEST_CASE("EstadosPorNumero") {
  Reportes reportes = {enviado(5, 1), enviado(6, 2), pendiente(1, 3)};
  const std::vector<EstadoDeUnReporte> estados = {{5, 1, EstadoDeReporte::resuelto},
                                                  {99, 1, EstadoDeReporte::visto},
                                                  {0, 1, EstadoDeReporte::visto}};
  aplicar_estados(reportes, estados);
  CHECK(reportes[0].ultimo_estado == EstadoDeReporte::resuelto);
  CHECK(reportes[1].ultimo_estado == EstadoDeReporte::nuevo);
  CHECK(reportes[2].ultimo_estado == EstadoDeReporte::desconocido);
  aplicar_estados(reportes, {});
  CHECK(reportes[0].ultimo_estado == EstadoDeReporte::resuelto);
}

TEST_CASE("SecretosSoloDeEnviados") {
  Reportes reportes = {pendiente(1, 200), enviado(1, 1), pendiente(2, 201)};
  for (std::uint32_t i = 2; i <= 30; ++i) {
    reportes.push_back(enviado(i, static_cast<std::uint8_t>(i)));
  }
  const auto secretos = secretos_enviados(reportes);
  REQUIRE(secretos.size() == ventrik::protocolo::kMaximoReportesPorConsulta);
  CHECK(secretos.front()[0] == 1);
  for (const auto& secreto : secretos) {
    CHECK(secreto[0] != 200);
    CHECK(secreto[0] != 201);
  }
  CHECK(secretos_enviados(Reportes{pendiente(1)}).empty());
  CHECK(secretos_enviados(Reportes()).empty());
}

TEST_CASE("SegundosDelBuzonConTope") {
  Reportes reportes = {pendiente(1)};
  PlanDeEnvios plan;
  CHECK(despues_de_mandar(reportes, 0, fin_de(ResultadoDelBuzon::demasiado_rapido, 4000000000u), plan, kAhora));
  CHECK(plan.proximo <= kAhora + std::chrono::hours(12));
  CHECK(plan.proximo == kAhora + std::chrono::hours(12));
  CHECK(plan.fallas == 1);
}

TEST_CASE("FallasNoDanLaVuelta") {
  Reportes reportes = {pendiente(1)};
  PlanDeEnvios plan;
  for (int i = 0; i < 300; ++i) {
    despues_de_mandar(reportes, 0, fin_de(ResultadoDelBuzon::lleno), plan, kAhora);
  }
  CHECK(plan.fallas == 6);
  CHECK(plan.proximo == kAhora + std::chrono::hours(12));
  CHECK(reportes[0].intentos == 254);
}

TEST_CASE("RechazadoNoSeReintenta") {
  Reportes reportes = {pendiente(100), pendiente(200)};
  PlanDeEnvios plan;
  plan.fallas = 2;
  plan.proximo = kAhora;
  CHECK(despues_de_mandar(reportes, 0, fin_de(ResultadoDelBuzon::rechazado), plan, kAhora));
  CHECK(reportes[0].intentos == kIntentosRechazado);
  CHECK(reportes[0].estado == EstadoLocalDeReporte::pendiente);
  CHECK(plan.fallas == 2);
  CHECK(plan.proximo == kAhora);
  const auto despues = kAhora + std::chrono::hours(48);
  CHECK(que_mandar(reportes, plan, despues) == std::optional<std::size_t>(1));
  CHECK(despues_de_mandar(reportes, 1, fin_de(ResultadoDelBuzon::rechazado), plan, kAhora));
  CHECK_FALSE(que_mandar(reportes, plan, despues).has_value());
}
