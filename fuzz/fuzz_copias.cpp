#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <set>
#include <vector>

#include <gsl/gsl>

#include "client/lista_guardada.h"
#include "client/reportes_guardados.h"
#include "common/protocol/directorio_fichas.h"

namespace {
void exigir(bool condicion) {
  if (!condicion) {
    std::abort();
  }
}

void probar_lista(gsl::span<const std::uint8_t> datos, bool permitir_esta_pc) {
  ventrik::protocolo::ReglasDeEnlace reglas;
  reglas.permitir_esta_pc = permitir_esta_pc;
  ventrik::cifrado::Huella::Bytes directorio{};
  if (datos.size() >= 38) {
    std::copy(datos.begin() + 6, datos.begin() + 38, directorio.begin());
  }
  const auto lista = ventrik::cliente::leer_lista_guardada(datos, directorio, reglas);
  if (!lista) {
    return;
  }
  exigir(lista->directorio == directorio);
  exigir(lista->fichas.size() <= ventrik::protocolo::kMaximoFichas);
  std::set<ventrik::cifrado::Huella::Bytes> huellas;
  for (const auto& ficha : lista->fichas) {
    exigir(ventrik::protocolo::es_ficha_publica_aceptable(ficha, reglas));
    exigir(huellas.insert(ficha.huella).second);
  }
  const auto armada = ventrik::cliente::armar_lista_guardada(*lista);
  exigir(!armada.empty() && armada.size() <= ventrik::cliente::kMaximoArchivoLista);
  const auto de_nuevo = ventrik::cliente::leer_lista_guardada(armada, directorio, reglas);
  exigir(de_nuevo && de_nuevo->version == lista->version && de_nuevo->fecha_ms == lista->fecha_ms &&
         de_nuevo->fichas.size() == lista->fichas.size() && ventrik::cliente::armar_lista_guardada(*de_nuevo) == armada);
}

void probar_reportes(gsl::span<const std::uint8_t> datos) {
  const auto reportes = ventrik::cliente::leer_reportes_guardados(datos);
  if (!reportes) {
    return;
  }
  exigir(reportes->size() <= ventrik::cliente::kMaximoReportesGuardados);
  std::set<std::vector<std::uint8_t>> secretos;
  for (const auto& reporte : *reportes) {
    exigir(secretos.insert(std::vector<std::uint8_t>(reporte.secreto.begin(), reporte.secreto.end())).second);
    if (reporte.estado == ventrik::cliente::EstadoLocalDeReporte::pendiente) {
      exigir(!reporte.cuerpo.empty() && reporte.cuerpo.size() <= ventrik::protocolo::kMaximoBytesReporte);
    } else {
      exigir(reporte.cuerpo.empty());
    }
  }
  const auto armado = ventrik::cliente::armar_reportes_guardados(*reportes);
  exigir(!armado.empty() && armado.size() <= ventrik::cliente::kMaximoArchivoReportes);
  const auto de_nuevo = ventrik::cliente::leer_reportes_guardados(armado);
  exigir(de_nuevo && de_nuevo->size() == reportes->size() &&
         ventrik::cliente::armar_reportes_guardados(*de_nuevo) == armado);
  auto copia = *reportes;
  ventrik::cliente::ReporteGuardado nuevo;
  nuevo.secreto[0] = 0xFF;
  ventrik::cliente::agregar_reporte(copia, nuevo);
  exigir(copia.size() <= ventrik::cliente::kMaximoReportesGuardados);
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t largo) {
  if (largo == 0) {
    return 0;
  }
  const gsl::span<const std::uint8_t> resto(datos + 1, largo - 1);
  switch (datos[0] % 3) {
    case 0:
      probar_lista(resto, false);
      break;
    case 1:
      probar_lista(resto, true);
      break;
    default:
      probar_reportes(resto);
      break;
  }
  return 0;
}
