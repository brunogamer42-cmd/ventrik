#include "client/reportes.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace ventrik::cliente {
namespace {
constexpr int kEsperas[] = {0, 30, 60, 120, 240, 480, 720};
}

std::chrono::minutes espera_de_reporte(std::uint8_t fallas) {
  return std::chrono::minutes(kEsperas[std::min<std::size_t>(fallas, 6)]);
}

std::optional<std::size_t> que_mandar(const std::vector<ReporteGuardado>& reportes, const PlanDeEnvios& plan,
                                      std::chrono::steady_clock::time_point ahora) {
  if (ahora < plan.proximo) {
    return std::nullopt;
  }
  std::optional<std::size_t> elegido;
  std::uint64_t menor_creado = 0;
  for (std::size_t i = 0; i < reportes.size(); ++i) {
    const auto& reporte = reportes[i];
    if (reporte.estado != EstadoLocalDeReporte::pendiente || reporte.intentos == kIntentosRechazado) {
      continue;
    }
    if (!elegido || reporte.creado_ms < menor_creado) {
      elegido = i;
      menor_creado = reporte.creado_ms;
    }
  }
  return elegido;
}

bool despues_de_mandar(std::vector<ReporteGuardado>& reportes, std::size_t cual, const FinDelBuzon& fin,
                       PlanDeEnvios& plan, std::chrono::steady_clock::time_point ahora) {
  if (cual >= reportes.size() || reportes[cual].estado != EstadoLocalDeReporte::pendiente) {
    return false;
  }
  auto& reporte = reportes[cual];
  const auto estado_antes = reporte.estado;
  const auto intentos_antes = reporte.intentos;
  const auto numero_antes = reporte.numero;
  const auto ultimo_antes = reporte.ultimo_estado;

  reporte.intentos = static_cast<std::uint8_t>(std::min(reporte.intentos + 1, 254));

  if (fin.resultado == ResultadoDelBuzon::listo && fin.numero != 0) {
    reporte.estado = EstadoLocalDeReporte::enviado;
    reporte.numero = fin.numero;
    reporte.ultimo_estado = protocolo::EstadoDeReporte::nuevo;
    plan.fallas = 0;
    plan.proximo = ahora;
  } else if (fin.resultado == ResultadoDelBuzon::rechazado) {
    reporte.intentos = kIntentosRechazado;
  } else if (fin.resultado == ResultadoDelBuzon::demasiado_rapido || fin.resultado == ResultadoDelBuzon::lleno) {
    plan.fallas = static_cast<std::uint8_t>(std::min(plan.fallas + 1, 6));
    const auto espera = std::chrono::duration_cast<std::chrono::seconds>(espera_de_reporte(plan.fallas));
    const auto segundos = std::chrono::seconds(std::min<std::uint32_t>(fin.segundos, 43200u));
    plan.proximo = ahora + std::max(segundos, espera);
  } else {
    plan.fallas = static_cast<std::uint8_t>(std::min(plan.fallas + 1, 6));
    plan.proximo = ahora + espera_de_reporte(plan.fallas);
  }

  return reporte.estado != estado_antes || reporte.intentos != intentos_antes || reporte.numero != numero_antes ||
         reporte.ultimo_estado != ultimo_antes;
}

std::vector<Secreto> secretos_enviados(const std::vector<ReporteGuardado>& reportes) {
  std::vector<Secreto> secretos;
  for (const auto& reporte : reportes) {
    if (reporte.estado != EstadoLocalDeReporte::enviado) {
      continue;
    }
    if (secretos.size() >= protocolo::kMaximoReportesPorConsulta) {
      break;
    }
    secretos.push_back(reporte.secreto);
  }
  return secretos;
}

void aplicar_estados(std::vector<ReporteGuardado>& reportes,
                     const std::vector<protocolo::EstadoDeUnReporte>& estados) {
  for (const auto& estado : estados) {
    if (estado.numero == 0) {
      continue;
    }
    for (auto& reporte : reportes) {
      if (reporte.estado == EstadoLocalDeReporte::enviado && reporte.numero == estado.numero) {
        reporte.ultimo_estado = estado.estado;
        break;
      }
    }
  }
}

}
